# K1007-012 — Orbit review candidates (owner-review package)

Status: **UNAPPROVED** — every decision is `pending` owner scientific
review. Classification is scientific eligibility, not approval; activation
requires approved decisions recorded in `evidence/review-manifest-v1.json`
(REQ-012-004). This report was produced by the read-only classifier
`kepler1007-orbit-review`; it activates nothing and modifies no draft.

Inputs: policy `assignments/K1007-012/scientific-activation-policy.md` (sha256 `bd992ea1589f9f7754c7e57492ee90309acc454a5f7f3538d9fdcf0428e1a4ea`)

Audit artifact `assignments/K1007-008/evidence/mu-classification.json` (sha256 `b1f8553f139420f08d034ba7fa23a8d72927fb320e3b2254ce77c073e1298366`, 21 pairs)

## Summary

| Classification | Count |
|---|---|
| activatable | 190 |
| review_required | 23 |
| deferred | 0 |
| rejected | 0 |
| excluded | 0 |
| **total** | 213 |

DB apply-batch identity: `bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a` (committed), manifest `ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf`, generator universe-populate 0.1.0 seed 20261215, catalog nasa-nexsci-pscomppars 20261214T211546Z.

P2 rung enabled for this run (OD-4 default: enabled, flagged).

## Named-case coverage (REQ-012-002)

Every assignment-mandated named case must appear below with its classification.
A `MISSING` row is a defect, not a classification.

| Subject | Classification | Reason codes | Audit class |
|---|---|---|---|
| Kepler-1007 b | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources |
| BD-10 3166 b | review_required | WARN-W01-UNRESOLVED | unresolved |
| Kepler-32 b | review_required | WARN-W01-UNRESOLVED | unresolved |
| Kepler-32 c | review_required | WARN-W01-UNRESOLVED | unresolved |
| BD+15 2375 b | review_required | WARN-W06-LOW-QUALITY-TPERI | — |
| BEBOP-4 AB b | review_required | BIND-CIRCUMBINARY-INCOMPLETE | explainable_catalog_mismatch_binary_host |
| 2MASS J01033563-5515561 AB b | review_required | BIND-CIRCUMBINARY-INCOMPLETE | — |

## Candidates requiring owner attention

### 11 UMi b

- solution_key: `pscomppars:k1007-004:11 UMi b`
- expected_canonical_hash: `1c65615e47f609c4af2ebf385ebe34795e5d096a795e6a68d6147164c8f51921`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=11 UMi b; solution_key=pscomppars:k1007-004:11 UMi b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.35827189445448115 exceeds tolerance 0.1 (values preserved)

### 16 Cyg B b

- solution_key: `pscomppars:k1007-004:16 Cyg B b`
- expected_canonical_hash: `94e43a9eb4fac48a0f6b6becf9aa213d79226dde94fc0e8ed313c6ee2e84032a`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=16 Cyg B b; solution_key=pscomppars:k1007-004:16 Cyg B b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.11518666715838113 exceeds tolerance 0.1 (values preserved)

### 2MASS J01033563-5515561 AB b

- solution_key: `pscomppars:k1007-004:2MASS J01033563-5515561 AB b`
- expected_canonical_hash: `8aaa5c24a9fffcfee8332a22ec1e0b21d7c2bd46b3a075704a06afc41368fd13`
- classification: **review_required**
- reason codes: `BIND-CIRCUMBINARY-INCOMPLETE`
- rung: P1_derived, coherence: coherent
- diagnostic: subject designation states a binary-pair (circumbinary) host but the system holds 1 star body(ies)
- diagnostic: subject_key=2MASS J01033563-5515561 AB b; solution_key=pscomppars:k1007-004:2MASS J01033563-5515561 AB b; rung=P1_derived; coherence=coherent; lifecycle=draft

### 2MASS J19383260+4603591 b

- solution_key: `pscomppars:k1007-004:2MASS J19383260+4603591 b`
- expected_canonical_hash: `aa51b710630ce2040ec0424d07515c1a6c3e9fa88827b1300dc30733458072d4`
- classification: **review_required**
- reason codes: `WARN-W01-MIXED-SOURCE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_mixed_sources`
- diagnostic: subject_key=2MASS J19383260+4603591 b; solution_key=pscomppars:k1007-004:2MASS J19383260+4603591 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.3080248581228431 exceeds tolerance 0.1 (values preserved)

### BD+03 2562 b

- solution_key: `pscomppars:k1007-004:BD+03 2562 b`
- expected_canonical_hash: `b9bd511e4430b659aecacaee63d26bbba31b5f8049646b1b8ae8c8d25b8eeaad`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=BD+03 2562 b; solution_key=pscomppars:k1007-004:BD+03 2562 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.10121950645040638 exceeds tolerance 0.1 (values preserved)

### BD+14 4559 b

- solution_key: `pscomppars:k1007-004:BD+14 4559 b`
- expected_canonical_hash: `84f118ca317d0fdd83e013a7b28d73317b01e530281e1d2978897161267153b6`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=BD+14 4559 b; solution_key=pscomppars:k1007-004:BD+14 4559 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.7827138613890322 exceeds tolerance 0.1 (values preserved)

### BD+15 2375 b

- solution_key: `pscomppars:k1007-004:BD+15 2375 b`
- expected_canonical_hash: `71b6dd74295f8c05a1fa2cfdb3a91a18af6ec46288bdadde53db6b6b352746c7`
- classification: **review_required**
- reason codes: `WARN-W06-LOW-QUALITY-TPERI`
- rung: P1_derived, coherence: incomplete
- diagnostic: subject_key=BD+15 2375 b; solution_key=pscomppars:k1007-004:BD+15 2375 b; rung=P1_derived; coherence=incomplete; lifecycle=draft
- warning: `W-06` — uncertainty 700 exceeds 0.5 of P (flagged; value preserved)

### BD+48 738 b

- solution_key: `pscomppars:k1007-004:BD+48 738 b`
- expected_canonical_hash: `88f0877505089dca409f884a9d6c3828acd60332ec52e148939f566bc8b73b66`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=BD+48 738 b; solution_key=pscomppars:k1007-004:BD+48 738 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.16826644942112187 exceeds tolerance 0.1 (values preserved)

### BD+48 740 b

- solution_key: `pscomppars:k1007-004:BD+48 740 b`
- expected_canonical_hash: `237edb5d85e4ec097f346d57debd200d523f00664bf7b64c7eb59cefc8bc760b`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=BD+48 740 b; solution_key=pscomppars:k1007-004:BD+48 740 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.11750621401456428 exceeds tolerance 0.1 (values preserved)

### BD-10 3166 b

- solution_key: `pscomppars:k1007-004:BD-10 3166 b`
- expected_canonical_hash: `687d8bb2b168930b0b86ffbc1fd7d42ab0b2c6c579555c082e669bb1ccd8c81a`
- classification: **review_required**
- reason codes: `WARN-W01-UNRESOLVED`
- rung: P1_derived, coherence: mixed_source, audit class: `unresolved`
- diagnostic: subject_key=BD-10 3166 b; solution_key=pscomppars:k1007-004:BD-10 3166 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.5227078123621164 exceeds tolerance 0.1 (values preserved)

### BD-13 2130 b

- solution_key: `pscomppars:k1007-004:BD-13 2130 b`
- expected_canonical_hash: `392affb1c4d56a22232873efdc53330b5d21875713a5aa90886cbc7c3c27cc60`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=BD-13 2130 b; solution_key=pscomppars:k1007-004:BD-13 2130 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.43830242076098697 exceeds tolerance 0.1 (values preserved)

### BD-14 3065 b

- solution_key: `pscomppars:k1007-004:BD-14 3065 b`
- expected_canonical_hash: `64f6ba6955615bff56fa3f87fed7da9ee0a4cbb15b72fcb30ae5756c1480bf13`
- classification: **review_required**
- reason codes: `WARN-W01-BINARY-HOST`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_binary_host`
- diagnostic: subject_key=BD-14 3065 b; solution_key=pscomppars:k1007-004:BD-14 3065 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.439949313561965 exceeds tolerance 0.1 (values preserved)

### BEBOP-3 b

- solution_key: `pscomppars:k1007-004:BEBOP-3 b`
- expected_canonical_hash: `fed2fba3f82c2fd7849329138469a413e26f3a4e9250303a944bbfb3ff18556b`
- classification: **review_required**
- reason codes: `WARN-W01-BINARY-HOST`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_binary_host`
- diagnostic: subject_key=BEBOP-3 b; solution_key=pscomppars:k1007-004:BEBOP-3 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.23899240891926862 exceeds tolerance 0.1 (values preserved)

### BEBOP-4 AB b

- solution_key: `pscomppars:k1007-004:BEBOP-4 AB b`
- expected_canonical_hash: `3aaad54773b034e5aba4fd0ccffc68dd19c36610673312605e745cc52b29f3d1`
- classification: **review_required**
- reason codes: `BIND-CIRCUMBINARY-INCOMPLETE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_binary_host`
- diagnostic: subject designation states a binary-pair (circumbinary) host but the system holds 1 star body(ies)
- diagnostic: subject_key=BEBOP-4 AB b; solution_key=pscomppars:k1007-004:BEBOP-4 AB b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.2567195375420026 exceeds tolerance 0.1 (values preserved)

### CFBDSIR J145829+101343 b

- solution_key: `pscomppars:k1007-004:CFBDSIR J145829+101343 b`
- expected_canonical_hash: `59aecd2f833ced9f151f771527a1b9d4776af69e80054acb4dba198f31a6ea6f`
- classification: **review_required**
- reason codes: `WARN-W01-WITHIN-UNCERTAINTY`
- rung: P1_derived, coherence: mixed_source, audit class: `consistent_within_uncertainty`
- diagnostic: subject_key=CFBDSIR J145829+101343 b; solution_key=pscomppars:k1007-004:CFBDSIR J145829+101343 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.2498068000164065 exceeds tolerance 0.1 (values preserved)

### HD 125595 b

- solution_key: `pscomppars:k1007-004:HD 125595 b`
- expected_canonical_hash: `39837ae84edbf824910a3cbc0dbfcfca437918c6986cc64f0b02a71ab740a366`
- classification: **review_required**
- reason codes: `WARN-W01-MIXED-SOURCE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_mixed_sources`
- diagnostic: subject_key=HD 125595 b; solution_key=pscomppars:k1007-004:HD 125595 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 1.4281295262740208 exceeds tolerance 0.1 (values preserved)

### HD 145675 c

- solution_key: `pscomppars:k1007-004:HD 145675 c`
- expected_canonical_hash: `660cf5b9a24478178f4e4d2a227cf9328176d8a967b3ca120307c83be8f31178`
- classification: **review_required**
- reason codes: `WARN-W01-MIXED-SOURCE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_mixed_sources`
- diagnostic: subject_key=HD 145675 c; solution_key=pscomppars:k1007-004:HD 145675 c; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 3.4110854182949097 exceeds tolerance 0.1 (values preserved)

### HD 160691 c

- solution_key: `pscomppars:k1007-004:HD 160691 c`
- expected_canonical_hash: `00af50c52b4ee0097f9fae96beacdb94c7e7c0484c9103a3be4750048936b7ac`
- classification: **review_required**
- reason codes: `WARN-W01-MIXED-SOURCE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_mixed_sources`
- diagnostic: subject_key=HD 160691 c; solution_key=pscomppars:k1007-004:HD 160691 c; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.4525203914873135 exceeds tolerance 0.1 (values preserved)

### HIP 41378 d

- solution_key: `pscomppars:k1007-004:HIP 41378 d`
- expected_canonical_hash: `78f8ac6fe524574d002dd05ccad2050fabee9743447550b36b9a757dece15056`
- classification: **review_required**
- reason codes: `WARN-W01-MIXED-SOURCE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_mixed_sources`
- diagnostic: subject_key=HIP 41378 d; solution_key=pscomppars:k1007-004:HIP 41378 d; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 1.260243462645263 exceeds tolerance 0.1 (values preserved)

### HIP 41378 e

- solution_key: `pscomppars:k1007-004:HIP 41378 e`
- expected_canonical_hash: `5553a1acc46e1a3f1f5fcd0098cc701a4e247d09e9b4237da9122cc69ec19078`
- classification: **review_required**
- reason codes: `WARN-W01-MIXED-SOURCE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_mixed_sources`
- diagnostic: subject_key=HIP 41378 e; solution_key=pscomppars:k1007-004:HIP 41378 e; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.7773834843982568 exceeds tolerance 0.1 (values preserved)

### Kepler-1007 b

- solution_key: `pscomppars:k1007-004:Kepler-1007 b`
- expected_canonical_hash: `ce0e7b2d150f4a4e6c400933f68602a1bee9c471c88e23d2b3f6252068fd2059`
- classification: **review_required**
- reason codes: `WARN-W01-MIXED-SOURCE`
- rung: P1_derived, coherence: mixed_source, audit class: `explainable_catalog_mismatch_mixed_sources`
- diagnostic: subject_key=Kepler-1007 b; solution_key=pscomppars:k1007-004:Kepler-1007 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.2482352921056694 exceeds tolerance 0.1 (values preserved)

### Kepler-32 b

- solution_key: `pscomppars:k1007-004:Kepler-32 b`
- expected_canonical_hash: `7ffb5e78177f8d59ff9da0ba37f630170c9e5e8aeeffc037a3d267c3d63d2d03`
- classification: **review_required**
- reason codes: `WARN-W01-UNRESOLVED`
- rung: P1_derived, coherence: mixed_source, audit class: `unresolved`
- diagnostic: subject_key=Kepler-32 b; solution_key=pscomppars:k1007-004:Kepler-32 b; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 0.17991531692398036 exceeds tolerance 0.1 (values preserved)

### Kepler-32 c

- solution_key: `pscomppars:k1007-004:Kepler-32 c`
- expected_canonical_hash: `82ea40db1b6b21d8371d60a3bc492d1bd7de310b320c88e73177c60ffad7f0ae`
- classification: **review_required**
- reason codes: `WARN-W01-UNRESOLVED`
- rung: P1_derived, coherence: mixed_source, audit class: `unresolved`
- diagnostic: subject_key=Kepler-32 c; solution_key=pscomppars:k1007-004:Kepler-32 c; rung=P1_derived; coherence=mixed_source; lifecycle=draft
- warning: `W-01` — relative difference 1.187215549005689 exceeds tolerance 0.1 (values preserved)

## All candidates (213)

| Subject | Classification | Reason codes | Audit class | Decision |
|---|---|---|---|---|
| 11 Com b | activatable | EL-OK | — | pending |
| 11 UMi b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| 14 And b | activatable | EL-OK | — | pending |
| 14 Her b | activatable | EL-OK | — | pending |
| 16 Cyg B b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| 17 Sco b | activatable | EL-OK | — | pending |
| 18 Del b | activatable | EL-OK | — | pending |
| 1RXS J160929.1-210524 b | activatable | EL-OK | — | pending |
| 24 Boo b | activatable | EL-OK | — | pending |
| 24 Sex b | activatable | EL-OK | — | pending |
| 24 Sex c | activatable | EL-OK | — | pending |
| 2M0437 b | activatable | EL-OK | — | pending |
| 2MASS J01033563-5515561 AB b | review_required | BIND-CIRCUMBINARY-INCOMPLETE | — | pending |
| 2MASS J01225093-2439505 b | activatable | EL-OK | — | pending |
| 2MASS J02192210-3925225 b | activatable | EL-OK | — | pending |
| 2MASS J0249-0557 c | activatable | EL-OK | — | pending |
| 2MASS J03590986+2009361 b | activatable | EL-OK | — | pending |
| 2MASS J04414489+2301513 b | activatable | EL-OK | — | pending |
| 2MASS J11550485-7919108 b | activatable | EL-OK | — | pending |
| 2MASS J12073346-3932539 b | activatable | EL-OK | — | pending |
| 2MASS J19383260+4603591 b | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources | pending |
| 2MASS J21252752-8138278 b | activatable | EL-OK | — | pending |
| 2MASS J22362452+4751425 b | activatable | EL-OK | — | pending |
| 2MASS J22501512+2325342 b | activatable | EL-OK | — | pending |
| 4 UMa b | activatable | EL-OK | — | pending |
| 47 UMa b | activatable | EL-OK | — | pending |
| 47 UMa c | activatable | EL-OK | — | pending |
| 47 UMa d | activatable | EL-OK | — | pending |
| 51 Eri b | activatable | EL-OK | — | pending |
| 51 Peg b | activatable | EL-OK | — | pending |
| 55 Cnc B b | activatable | EL-OK | — | pending |
| 55 Cnc B c | activatable | EL-OK | — | pending |
| 6 Lyn b | activatable | EL-OK | — | pending |
| 61 Vir b | activatable | EL-OK | — | pending |
| 61 Vir c | activatable | EL-OK | — | pending |
| 61 Vir d | activatable | EL-OK | — | pending |
| 7 CMa b | activatable | EL-OK | — | pending |
| 7 CMa c | activatable | EL-OK | — | pending |
| 70 Vir b | activatable | EL-OK | — | pending |
| 75 Cet b | activatable | EL-OK | — | pending |
| 75 Cet c | activatable | EL-OK | — | pending |
| 8 UMi b | activatable | EL-OK | — | pending |
| 81 Cet b | activatable | EL-OK | — | pending |
| 91 Aqr b | activatable | EL-OK | — | pending |
| AB Aur b | activatable | EL-OK | — | pending |
| AB Pic b | activatable | EL-OK | — | pending |
| AF Lep b | activatable | EL-OK | — | pending |
| AT2021ueyL b | activatable | EL-OK | — | pending |
| BD+03 2562 b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| BD+05 4868 A b | activatable | EL-OK | — | pending |
| BD+14 4559 b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| BD+15 2375 b | review_required | WARN-W06-LOW-QUALITY-TPERI | — | pending |
| BD+15 2940 b | activatable | EL-OK | — | pending |
| BD+20 2457 b | activatable | EL-OK | — | pending |
| BD+20 2457 c | activatable | EL-OK | — | pending |
| BD+20 274 b | activatable | EL-OK | — | pending |
| BD+20 594 b | activatable | EL-OK | — | pending |
| BD+37 3172 b | activatable | EL-OK | — | pending |
| BD+42 2315 b | activatable | EL-OK | — | pending |
| BD+45 564 b | activatable | EL-OK | — | pending |
| BD+48 738 b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| BD+48 740 b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| BD+49 828 b | activatable | EL-OK | — | pending |
| BD+55 362 b | activatable | EL-OK | — | pending |
| BD+60 1417 b | activatable | EL-OK | — | pending |
| BD+63 1405 b | activatable | EL-OK | — | pending |
| BD-06 1339 b | activatable | EL-OK | — | pending |
| BD-06 1339 c | activatable | EL-OK | — | pending |
| BD-10 3166 b | review_required | WARN-W01-UNRESOLVED | unresolved | pending |
| BD-11 4672 b | activatable | EL-OK | — | pending |
| BD-11 4672 c | activatable | EL-OK | — | pending |
| BD-13 2130 b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| BD-14 3065 b | review_required | WARN-W01-BINARY-HOST | explainable_catalog_mismatch_binary_host | pending |
| BD-17 63 b | activatable | EL-OK | — | pending |
| BEBOP-3 b | review_required | WARN-W01-BINARY-HOST | explainable_catalog_mismatch_binary_host | pending |
| BEBOP-4 AB b | review_required | BIND-CIRCUMBINARY-INCOMPLETE | explainable_catalog_mismatch_binary_host | pending |
| Barnard b | activatable | EL-OK | — | pending |
| Barnard c | activatable | EL-OK | — | pending |
| Barnard d | activatable | EL-OK | — | pending |
| Barnard e | activatable | EL-OK | — | pending |
| CD Cet b | activatable | EL-OK | — | pending |
| CD-35 2722 B b | activatable | EL-OK | — | pending |
| CFBDSIR J145829+101343 b | review_required | WARN-W01-WITHIN-UNCERTAINTY | consistent_within_uncertainty | pending |
| GJ 508.2 b | activatable | EL-OK | — | pending |
| HD 10180 c | activatable | EL-OK | — | pending |
| HD 10180 d | activatable | EL-OK | — | pending |
| HD 10180 e | activatable | EL-OK | — | pending |
| HD 10180 f | activatable | EL-OK | — | pending |
| HD 10180 g | activatable | EL-OK | — | pending |
| HD 10180 h | activatable | EL-OK | — | pending |
| HD 108236 b | activatable | EL-OK | — | pending |
| HD 108236 c | activatable | EL-OK | — | pending |
| HD 108236 e | activatable | EL-OK | — | pending |
| HD 108236 f | activatable | EL-OK | — | pending |
| HD 125595 b | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources | pending |
| HD 134606 b | activatable | EL-OK | — | pending |
| HD 134606 c | activatable | EL-OK | — | pending |
| HD 134606 d | activatable | EL-OK | — | pending |
| HD 134606 e | activatable | EL-OK | — | pending |
| HD 134606 f | activatable | EL-OK | — | pending |
| HD 145675 c | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources | pending |
| HD 158259 b | activatable | EL-OK | — | pending |
| HD 158259 c | activatable | EL-OK | — | pending |
| HD 158259 d | activatable | EL-OK | — | pending |
| HD 158259 e | activatable | EL-OK | — | pending |
| HD 158259 f | activatable | EL-OK | — | pending |
| HD 160691 b | activatable | EL-OK | — | pending |
| HD 160691 c | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources | pending |
| HD 160691 d | activatable | EL-OK | — | pending |
| HD 160691 e | activatable | EL-OK | — | pending |
| HD 175607 b | activatable | EL-OK | — | pending |
| HD 176986 b | activatable | EL-OK | — | pending |
| HD 176986 c | activatable | EL-OK | — | pending |
| HD 176986 d | activatable | EL-OK | — | pending |
| HD 179079 b | activatable | EL-OK | — | pending |
| HD 181433 b | activatable | EL-OK | — | pending |
| HD 181433 c | activatable | EL-OK | — | pending |
| HD 181433 d | activatable | EL-OK | — | pending |
| HD 191939 b | activatable | EL-OK | — | pending |
| HD 191939 c | activatable | EL-OK | — | pending |
| HD 191939 d | activatable | EL-OK | — | pending |
| HD 191939 e | activatable | EL-OK | — | pending |
| HD 191939 f | activatable | EL-OK | — | pending |
| HD 191939 g | activatable | EL-OK | — | pending |
| HD 202696 b | activatable | EL-OK | — | pending |
| HD 202696 c | activatable | EL-OK | — | pending |
| HD 215152 b | activatable | EL-OK | — | pending |
| HD 215152 c | activatable | EL-OK | — | pending |
| HD 215152 d | activatable | EL-OK | — | pending |
| HD 215152 e | activatable | EL-OK | — | pending |
| HD 23472 b | activatable | EL-OK | — | pending |
| HD 23472 c | activatable | EL-OK | — | pending |
| HD 23472 d | activatable | EL-OK | — | pending |
| HD 23472 e | activatable | EL-OK | — | pending |
| HD 23472 f | activatable | EL-OK | — | pending |
| HD 40307 b | activatable | EL-OK | — | pending |
| HD 40307 c | activatable | EL-OK | — | pending |
| HD 40307 d | activatable | EL-OK | — | pending |
| HD 40307 f | activatable | EL-OK | — | pending |
| HD 40307 g | activatable | EL-OK | — | pending |
| HIP 41378 b | activatable | EL-OK | — | pending |
| HIP 41378 c | activatable | EL-OK | — | pending |
| HIP 41378 d | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources | pending |
| HIP 41378 e | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources | pending |
| HIP 41378 f | activatable | EL-OK | — | pending |
| HIP 41378 g | activatable | EL-OK | — | pending |
| K2-138 b | activatable | EL-OK | — | pending |
| K2-138 c | activatable | EL-OK | — | pending |
| K2-138 d | activatable | EL-OK | — | pending |
| K2-138 e | activatable | EL-OK | — | pending |
| K2-138 f | activatable | EL-OK | — | pending |
| K2-138 g | activatable | EL-OK | — | pending |
| K2-268 b | activatable | EL-OK | — | pending |
| K2-268 c | activatable | EL-OK | — | pending |
| K2-268 d | activatable | EL-OK | — | pending |
| K2-268 e | activatable | EL-OK | — | pending |
| K2-268 f | activatable | EL-OK | — | pending |
| K2-384 b | activatable | EL-OK | — | pending |
| K2-384 c | activatable | EL-OK | — | pending |
| K2-384 d | activatable | EL-OK | — | pending |
| K2-384 e | activatable | EL-OK | — | pending |
| K2-384 f | activatable | EL-OK | — | pending |
| Kepler-1007 b | review_required | WARN-W01-MIXED-SOURCE | explainable_catalog_mismatch_mixed_sources | pending |
| Kepler-102 b | activatable | EL-OK | — | pending |
| Kepler-102 c | activatable | EL-OK | — | pending |
| Kepler-102 d | activatable | EL-OK | — | pending |
| Kepler-102 e | activatable | EL-OK | — | pending |
| Kepler-102 f | activatable | EL-OK | — | pending |
| Kepler-11 b | activatable | EL-OK | — | pending |
| Kepler-11 c | activatable | EL-OK | — | pending |
| Kepler-11 d | activatable | EL-OK | — | pending |
| Kepler-11 e | activatable | EL-OK | — | pending |
| Kepler-11 f | activatable | EL-OK | — | pending |
| Kepler-11 g | activatable | EL-OK | — | pending |
| Kepler-169 b | activatable | EL-OK | — | pending |
| Kepler-169 c | activatable | EL-OK | — | pending |
| Kepler-169 d | activatable | EL-OK | — | pending |
| Kepler-169 e | activatable | EL-OK | — | pending |
| Kepler-169 f | activatable | EL-OK | — | pending |
| Kepler-292 b | activatable | EL-OK | — | pending |
| Kepler-292 c | activatable | EL-OK | — | pending |
| Kepler-292 d | activatable | EL-OK | — | pending |
| Kepler-292 e | activatable | EL-OK | — | pending |
| Kepler-292 f | activatable | EL-OK | — | pending |
| Kepler-32 b | review_required | WARN-W01-UNRESOLVED | unresolved | pending |
| Kepler-32 c | review_required | WARN-W01-UNRESOLVED | unresolved | pending |
| Kepler-32 d | activatable | EL-OK | — | pending |
| Kepler-32 e | activatable | EL-OK | — | pending |
| Kepler-32 f | activatable | EL-OK | — | pending |
| Kepler-33 b | activatable | EL-OK | — | pending |
| Kepler-33 c | activatable | EL-OK | — | pending |
| Kepler-33 d | activatable | EL-OK | — | pending |
| Kepler-33 e | activatable | EL-OK | — | pending |
| Kepler-33 f | activatable | EL-OK | — | pending |
| Kepler-451 c | activatable | EL-OK | — | pending |
| Kepler-451 d | activatable | EL-OK | — | pending |
| Kepler-62 b | activatable | EL-OK | — | pending |
| Kepler-62 c | activatable | EL-OK | — | pending |
| Kepler-62 d | activatable | EL-OK | — | pending |
| Kepler-62 e | activatable | EL-OK | — | pending |
| Kepler-62 f | activatable | EL-OK | — | pending |
| L 98-59 b | activatable | EL-OK | — | pending |
| L 98-59 c | activatable | EL-OK | — | pending |
| L 98-59 d | activatable | EL-OK | — | pending |
| L 98-59 e | activatable | EL-OK | — | pending |
| L 98-59 f | activatable | EL-OK | — | pending |
| TOI-1136 b | activatable | EL-OK | — | pending |
| TOI-1136 c | activatable | EL-OK | — | pending |
| TOI-1136 d | activatable | EL-OK | — | pending |
| TOI-1136 e | activatable | EL-OK | — | pending |
| TOI-1136 f | activatable | EL-OK | — | pending |
| TOI-1136 g | activatable | EL-OK | — | pending |
| TOI-1233.01 | activatable | EL-OK | — | pending |


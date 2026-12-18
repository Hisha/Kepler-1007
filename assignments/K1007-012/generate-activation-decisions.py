#!/usr/bin/env python3
"""K1007-012 Phase 2: deterministic generator of the owner-approved
activation decisions artifact (evidence/activation-decisions-v1.json) from
the Phase 1 review manifest (evidence/review-manifest-v1.json).

The artifact is the machine-readable record of owner decision D-012-08
(2026-12-16), taken under the owner directive D-012-07: proceed under the
approved Hybrid C policy (K1007-009) without individual approval for
routine scientific-data decisions.

Mapping encoded here (NOT at run time — see activation-contract.md §1.1):
  * classification `activatable` (EL-OK)            -> approve
  * `review_required` with W-01/W-06 warning codes  -> approve WITH the
    caveat named in decision_note (warnings are preserved untouched in
    orbit_scientific_warnings; documented warnings are not exclusion)
  * `review_required` with BIND-CIRCUMBINARY-INCOMPLETE -> defer with the
    blocker recorded (no body/barycenter invention; solution stays draft)
  * anything else                                   -> HARD FAILURE
    (fail-closed: the generator refuses to emit an unmapped decision)

Fail-closed guards: the manifest must carry the pinned state_hash, the
pinned counts, the pinned apply-batch generator triple, the pinned
development database name, the pinned named cases, and a pinned defer set.
Any deviation is a stale/foreign input and aborts without writing output.

Determinism: re-running on the same manifest reproduces the artifact
byte-identically (sorted candidate order, fixed key order, ASCII-only,
single trailing newline).
"""

import hashlib
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
MANIFEST_PATH = HERE / "evidence" / "review-manifest-v1.json"
OUTPUT_PATH = HERE / "evidence" / "activation-decisions-v1.json"

# ── Pins (from the Phase 1 evidence; deviation => refuse) ───────────────────
PINNED_STATE_HASH = (
    "433ba8d3453f92cc3c534c93fc77a4aa9686b816517f99580e21c1b87a42d6c9"
)
PINNED_COUNTS = {
    "total": 213,
    "activatable": 190,
    "review_required": 23,
    "deferred": 0,
    "rejected": 0,
    "excluded": 0,
}
PINNED_GENERATOR = {"key": "universe-populate", "version": "0.1.0",
                    "seed": 20261215}
PINNED_DATABASE = "kepler1007"
PINNED_NAMED_CASES = [
    "Kepler-1007 b",
    "BD-10 3166 b",
    "Kepler-32 b",
    "Kepler-32 c",
    "BD+15 2375 b",
    "BEBOP-4 AB b",
    "2MASS J01033563-5515561 AB b",
]
PINNED_DEFER_SUBJECTS = {"BEBOP-4 AB b", "2MASS J01033563-5515561 AB b"}

WARNING_CODES = {
    "WARN-W01-WITHIN-UNCERTAINTY",
    "WARN-W01-MIXED-SOURCE",
    "WARN-W01-UNRESOLVED",
    "WARN-W01-BINARY-HOST",
    "WARN-W06-LOW-QUALITY-TPERI",
}
BIND_BLOCKER = "BIND-CIRCUMBINARY-INCOMPLETE"
HASH_RE = re.compile(r"^[0-9a-f]{64}$")

AUTHORITY = (
    "Owner directive D-012-07 (2026-12-16): proceed under the approved "
    "Hybrid C policy (K1007-009) without individual approval for routine "
    "scientific-data decisions. Decision mapping D-012-08 (2026-12-16): "
    "211 approve / 2 defer. Classification basis: "
    "evidence/review-manifest-v1.json (state_hash "
    + PINNED_STATE_HASH + ")."
)


def fail(message: str) -> None:
    print(f"generate-activation-decisions: {message}", file=sys.stderr)
    sys.exit(3)


def main() -> None:
    manifest_bytes = MANIFEST_PATH.read_bytes()
    manifest = json.loads(manifest_bytes)

    # ── Input identity / staleness guards ───────────────────────────────────
    if manifest.get("manifest_version") != 1:
        fail("manifest_version is not 1")
    if manifest.get("assignment") != "K1007-012":
        fail("manifest assignment is not K1007-012")
    if manifest.get("status") != "UNAPPROVED":
        fail("manifest status is not UNAPPROVED (Phase 1 artifact)")
    if manifest.get("state_hash") != PINNED_STATE_HASH:
        fail("manifest state_hash does not match the pinned Phase 1 value")
    if manifest.get("counts") != PINNED_COUNTS:
        fail("manifest counts do not match the pinned Phase 1 values")
    apply_batch = manifest.get("apply_batch") or {}
    generator = apply_batch.get("generator") or {}
    if generator != PINNED_GENERATOR:
        fail("manifest apply_batch.generator does not match the pinned "
             "universe-populate identity")
    database = manifest.get("database") or {}
    if database.get("name") != PINNED_DATABASE or database.get("pre_live") is not True:
        fail("manifest database identity is not the pre-LIVE development "
             "database kepler1007")

    candidates = manifest.get("candidates")
    if not isinstance(candidates, list) or len(candidates) != PINNED_COUNTS["total"]:
        fail("manifest candidates do not match the pinned total")
    keys = [c.get("solution_key") for c in candidates]
    if keys != sorted(keys):
        fail("manifest candidates are not sorted by solution_key")
    if len(set(keys)) != len(keys):
        fail("manifest candidates contain duplicate solution_key values")

    subjects = {c.get("subject_key") for c in candidates}
    for name in PINNED_NAMED_CASES:
        if name not in subjects:
            fail(f"named case '{name}' is missing from the manifest")

    # ── Decision mapping (D-012-08) ─────────────────────────────────────────
    decisions = []
    defer_subjects = set()
    for cand in candidates:
        solution_key = cand["solution_key"]
        subject_key = cand["subject_key"]
        expected_hash = cand.get("expected_canonical_hash", "")
        if not HASH_RE.match(expected_hash):
            fail(f"{solution_key}: expected_canonical_hash is not 64 hex chars")
        classification = cand.get("classification")
        codes = cand.get("reason_codes") or []
        if not isinstance(codes, list) or not all(isinstance(c, str) for c in codes):
            fail(f"{solution_key}: reason_codes is not a string list")

        if classification == "activatable":
            if codes != ["EL-OK"]:
                fail(f"{solution_key}: activatable candidate with reason "
                     f"codes {codes}")
            decision = "approve"
            note = (
                "Approved under D-012-08: scientifically eligible (EL-OK) "
                "under the approved Hybrid C policy (K1007-009); P1_derived "
                "draft with a complete element set."
            )
        elif classification == "review_required":
            if BIND_BLOCKER in codes:
                decision = "defer"
                defer_subjects.add(subject_key)
                note = (
                    "Deferred under D-012-08: blocker BIND-CIRCUMBINARY-"
                    "INCOMPLETE - subject is a circumbinary (AB) planet but "
                    "binds only to a single-star system; no barycenter "
                    "mapping exists (REQ-012-005: no body/parent invention). "
                    "Solution remains draft; no database change."
                )
            elif codes and set(codes) <= WARNING_CODES:
                decision = "approve"
                note = (
                    "Approved under D-012-08 with recorded caveat: "
                    + ", ".join(codes)
                    + ". Scientific warnings are preserved untouched in "
                    "orbit_scientific_warnings; activation neither "
                    "suppresses nor alters them. Policy basis: K1007-009 "
                    "Hybrid C (documented warnings are not exclusion)."
                )
            else:
                fail(f"{solution_key}: review_required with unmapped reason "
                     f"codes {codes} (fail-closed)")
        else:
            fail(f"{solution_key}: classification '{classification}' cannot "
                 "be mapped to a decision (fail-closed)")

        decisions.append({
            "solution_key": solution_key,
            "subject_key": subject_key,
            "expected_canonical_hash": expected_hash,
            "classification": classification,
            "reason_codes": codes,
            "decision": decision,
            "decision_note": note,
        })

    if defer_subjects != PINNED_DEFER_SUBJECTS:
        fail(f"defer set {sorted(defer_subjects)} does not match the pinned "
             f"D-012-08 defer set {sorted(PINNED_DEFER_SUBJECTS)}")

    approve = sum(1 for d in decisions if d["decision"] == "approve")
    defer = sum(1 for d in decisions if d["decision"] == "defer")
    reject = sum(1 for d in decisions if d["decision"] == "reject")
    if (approve, defer, reject) != (211, 2, 0):
        fail(f"decision counts {(approve, defer, reject)} do not match the "
             "pinned D-012-08 outcome (211/2/0)")

    artifact = {
        "decisions_version": 1,
        "assignment": "K1007-012",
        "status": "APPROVED",
        "authority": AUTHORITY,
        "review_manifest": {
            "path": "assignments/K1007-012/evidence/review-manifest-v1.json",
            "sha256": hashlib.sha256(manifest_bytes).hexdigest(),
            "state_hash": PINNED_STATE_HASH,
        },
        "target_run": {
            "generator_key": PINNED_GENERATOR["key"],
            "generator_version": PINNED_GENERATOR["version"],
            "seed": PINNED_GENERATOR["seed"],
        },
        "counts": {
            "total": len(decisions),
            "approve": approve,
            "defer": defer,
            "reject": reject,
        },
        "candidates": decisions,
    }

    text = json.dumps(artifact, indent=2, ensure_ascii=True) + "\n"
    OUTPUT_PATH.write_text(text, encoding="ascii")
    print(f"wrote {OUTPUT_PATH} ({len(decisions)} candidates: "
          f"{approve} approve / {defer} defer / {reject} reject)")
    print(f"decisions sha256: "
          f"{hashlib.sha256(text.encode('ascii')).hexdigest()}")


if __name__ == "__main__":
    main()

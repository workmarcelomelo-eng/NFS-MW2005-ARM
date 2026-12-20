# lift/

Static x86 to C lift of `speed.exe` (NFS Most Wanted, build Oct 19 2005).

- `run_lift.sh` runs the whole pipeline into `gen/` (gitignored). See the header of the script.
- `run_lift.py` is the driver: `catalog` and `lift` subcommands. It calls pcrecomp's `lift32.Lifter`.
- `check_lift.sh` checks `gen/lift_stats.json` (zero lift failures, enough functions).
- `identify.py` and `normalize_exe.py` are the first two steps.

## pcrecomp

The lifter is not in this repository. It is pcrecomp, checked out at `third_party/pcrecomp` (git-ignored, not committed here). The pinned state is:

    upstream sp00nznet/pcrecomp @ 35548b8
    + patches/pcrecomp/0001-0018

Set it up in WSL, in the repository root:

    git clone https://github.com/sp00nznet/pcrecomp.git third_party/pcrecomp
    cd third_party/pcrecomp && git checkout 35548b8
    git am ../../patches/pcrecomp/*.patch

`git am` needs a committer identity in `third_party/pcrecomp` (`git config user.name` and `user.email`).

Rules for changes to pcrecomp:

- Edit the checkout, commit there, then export with `git format-patch -1 --stdout <sha> > patches/pcrecomp/NNNN-<topic>.patch`.
- Patches are numbered in order. Do not edit an earlier numbered patch.
- Commit the patch file here. Never commit `third_party/pcrecomp`.

## Patches

| Patch | What it changes |
|---|---|
| 0015-lift32-lock-prefixed-forms | `lift32.py`: `lock xadd` and `lock cmpxchg` (8, 16, 32 bit) lift to C instead of `RECOMP_UNIMPL`. Adds `tools/lift/test_lock32.py`. |
| 0016-lift32-fcom-keeps-eflags | `lift32.py`: `fcom`, `fcomp`, `fcompp`, `fucom`, `fucomp`, `fucompp` no longer replace the EFLAGS state (only the fcomi family does). A `jcc` between the compare and `fnstsw` reads the flags of the instruction before it. Changes 6 jumps in speed.exe (0x47A63D, 0x6921B0, 0x692289, 0x6A33A8, 0x6A3406, 0x81CE1C). Test: `tests/lift/test_fcom_eflags.py`. |
| 0017-lift32-fistp-word-indefinite | `fist`/`fistp` to 16 bits store 0x8000 when the value does not fit, as the x87 does. Test: `tests/lift/test_fistp_word.py`. |
| 0018-simd32-packed-integer-ops | Packed integer MMX/SSE2 operations go through vector helpers, NEON on arm64. Test: `tests/lift/check_simd_neon.sh`. |

0001-0014 came from an earlier project (see `THIRD_PARTY_NOTICES.md`); each patch applies on top of the one before it.

Note on lock semantics (also in the patch message): the lock prefix is not modelled. The runtime runs lifted code under one machine lock (native32), so a plain read-modify-write is atomic against other guest threads.

## Tests

Lifter tests run in WSL from the pcrecomp checkout:

    cd third_party/pcrecomp && python3 tools/lift/test_lock32.py

Expected output: `lock forms: ok (10 encodings)`.

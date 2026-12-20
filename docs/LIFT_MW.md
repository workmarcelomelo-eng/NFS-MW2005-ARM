# speed.exe lift report (M1)

Input: `speed.exe`, SHA-1 `eb0a5d2c505ca0f18dee1c33988a1de413a0c824`, 6029312 bytes, build "Oct 19 2005" (see `IDENTIFY_SPEED_EXE.json`). The game folder was read only; the analysis copy is in `~/mw-work` (WSL), outside the repo.

## Results

| Metric | Value |
|---|---|
| Functions lifted | 40082 |
| Lift failures | 0 |
| RECOMP_UNIMPL sites | 49 with patch 0015 (73 before it; breakdown below), 51 with all 18 patches |
| Generated C files | 101 (`gen/recomp_0000.c` … `recomp_0100.c`) |
| Generated C lines | 5,307,715 |
| ICALL sites | 19506 |
| ITAIL sites | 5871 |
| Overridden / excluded functions | 0 / 0 |
| Lift stage time | 54 s (catalog: 184 s) |

Check: `bash lift/check_lift.sh gen` prints, with all patches, `functions=40082 lift_failures=0 recomp_unimpl=51` then `PASS`.

Patch 0015 (`lock xadd` / `lock cmpxchg` lift to C, see `lift/README.md`): functions 40082 -> 40082, recomp_unimpl 73 -> 49, `lock` 24 -> 0.

## RECOMP_UNIMPL breakdown

`int` 16, `insd` 7, `aas` 4, `insb` 3, `int1` 2, `iretd` 2, `hlt` 2, `cli` 2, `sidt` 1, `rdpmc` 1, `pmuludq` 1, `aam` 1, `sldt` 1, `daa` 1, `das` 1, `aaa` 1, `bound` 1, `arpl` 1, `lcall` 1. (`lock` 0, was 24: now lifted by patch 0015.)

Most of these are privileged or rare instructions that a user-mode game should not reach. `pmuludq` (1) is the one to check first, when the runtime reaches it.

## Flag consumers (setcc census)

Question: is setcc lost by the lifter? Answer for this build (pcrecomp 7227e9d, patches 0001-0015): no.

| Instruction family | In catalogued blocks | Missing from gen/ C |
|---|---|---|
| setcc | 1514 | 0 |
| jcc | 92727 | 0 |
| sbb / adc | 949 | 0 |
| cmovcc | 0 (none in speed.exe) | 0 |

Every setcc line in gen/ has a value form, `(cond) ? 1 : 0`, written to the register or memory destination (2995 lines carry the 1514 addresses). The only `RECOMP_UNIMPL` sites are the 49 listed above.

The pcrecomp differential test `tools/lift/difftest.py` (Unicorn 2.1.4 as reference) passes 246/246 on this checkout, including setcc after test, and, add, inc, dec, sub and bt.

`sub_005864B0` (gen/recomp_0026.c) matches the original bytes. Eight `cmp esi, eax; setne` sites feed an `and` chain into al, and the caller at 0x005A48C8 (gen/recomp_0028.c) tests al with `test al, al; je`. The branch polarity is defined.

Checks (see `tests/lift/`):

- `python3 tests/lift/test_setcc.py`: lifts all 16 setcc codes after cmp and test, to a register and to memory.
- `bash tests/lift/check_setcc.sh` (with `CENSUS=1` to also run `setcc_census.py` against `~/mw-work`).

Running difftest here: the compiler call needs `-lm`, and the harness does not quote paths with spaces. Use a space-free symlink to the checkout and set `RECOMP_CC` to a `cc "$@" -lm` wrapper.

## Commands used

```
# Environment: WSL Ubuntu-22.04
git clone https://github.com/sp00nznet/pcrecomp.git third_party/pcrecomp
cd third_party/pcrecomp && git checkout 35548b8
git am ../../patches/pcrecomp/*.patch   # 0001-0018

bash lift/run_lift.sh /path/to/speed.exe
```

`run_lift.sh` runs identify, normalize, vtable and RTTI seeds, merge, catalog and lift, then `check_lift.sh`.

The first full run produced the catalog and then failed in the lift step. The cause was a UTF-8 BOM in `config/overrides.txt`, written by PowerShell. The fix was to rewrite the config files without BOM. The lift was then rerun alone:

```
MW_EXE_SHA1=eb0a5d2c505ca0f18dee1c33988a1de413a0c824 \
PCRECOMP=third_party/pcrecomp \
python3 lift/run_lift.py lift ~/mw-work/speed.analysis.exe ~/mw-work/catalog.json gen
bash lift/check_lift.sh gen
```


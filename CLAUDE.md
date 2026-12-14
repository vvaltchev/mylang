# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with
code in this repository.

> **READ `README.md` IN FULL BEFORE TOUCHING ANYTHING.** This is a small project
> and the README is
> the complete language specification (every keyword, every builtin, every
> semantic rule, with
> examples). It is not optional reference material to consult on demand — read
> the whole thing up
> front, once, so you know the language the interpreter implements. This
> CLAUDE.md covers the *C++
> implementation*; the README covers the *language*. You need both in your head
> before making changes.
>
> **`docs/` is the on-demand half.** CLAUDE.md keeps what you must know
> before you start: the rules, the invariants, the traps, the map of what
> lives where. The detail that only helps once you are already inside a
> subsystem lives in `docs/` and is named at the point where you would need
> it — `docs/jit-optimizations.md` (the JIT/VM per-change record) and
> `docs/myv-format.txt` (the stored-bytecode byte spec). A pointer to one of
> those is an instruction to READ IT, not a footnote.

> **KEEP THE DOCS IN SYNC WITH THE SOURCE — IN THE SAME CHANGE.** `README.md`
> and this `CLAUDE.md`
> are part of the codebase, not afterthoughts. Any code change must carry its
> documentation update in
> the *same commit*, never as a follow-up:
> - **`README.md`** whenever script-visible behavior changes — a
>   new/removed/renamed keyword, builtin,
>   operator, or numeric constant; changed semantics; new error conditions.
>   README is the language
>   spec; if it and the interpreter disagree, that's a bug.
> - **`CLAUDE.md`** whenever the *implementation* shape changes — a new source
>   file or `.cpp.h`, a new
>   `TypeE`/AST node, a changed design rule or invariant, a new convention, or
>   anything that would make
>   a sentence in this file wrong. After editing code, reread the relevant
>   CLAUDE.md section and fix any
>   statement the change just falsified.
> - **`docs/jit-optimizations.md`** whenever you change the JIT or the VM's
>   op set — it holds the per-change record (what each optimization does,
>   what it measured, which guard makes it sound, which sabotage was watched
>   failing). Add your entry there, not here; only a RULE that a future
>   reader must obey *before* knowing they are in that area belongs in
>   CLAUDE.md.
> - **⛔ `docs/myv-format.txt` IS ALWAYS UP TO DATE — HARD RULE
>   (maintainer-set, 2026-08-09).** It is not "documentation of" the format,
>   it IS the format's specification: it describes every record, in order,
>   with its exact byte encoding, and a third party must be able to write a
>   reader from it ALONE. So any change to what `myv_write` emits or
>   `myv_read` accepts — a new field, a changed width, a new pool, a bumped
>   `MYV_FORMAT_VERSION`, a new validation rule — updates this file in the
>   SAME commit. There is no "I'll sync the doc later": later means a reader
>   who trusts it produces a corrupt image.
>
>   **IT HAS A MACHINE CHECK, SO "I THINK IT'S FINE" IS NEVER THE ANSWER:**
>
>       make -j BUILD_DIR=build-claude/dbg TESTS=1 OPT=0
>       ./build-claude/dbg/mylang -c samples/gcd -o /tmp/gcd.myv
>       tests/myv_doc_check /tmp/gcd.myv
>
>   That script is written from the DOCUMENT and deliberately not from
>   `serialize.cpp`; consuming an image to exactly EOF is what proves the doc
>   complete. **RUN IT after any serializer change** — and note it was found
>   FAILING on 2026-08-09, the doc stale at v10 while the format was at v13
>   (v11 `proven_type`, v12 capture Locs, v13 `base_locs` had all landed
>   without it). That is the failure this rule exists to prevent.
>
> A change that alters behavior or architecture but leaves the docs stale is
> incomplete.

## ⛔ TERMINOLOGY: "BYTECODE INLINING", NEVER "SPLICE" (maintainer-set,
## 2026-10-02 - a HARD RULE)

Say **"bytecode inlining"** for the transform and **"the bytecode
inliner"** for the pass - in replies, reports, commit messages, comments
and docs. **Never "splice", "spliced" or "splicing" for it.** MyLang has
TWO inliners (the AST inliner, which rewrites the tree before any
bytecode exists, and the bytecode inliner, which pastes a callee's
compiled bytecode into its caller's chunk), and a private word for one of
them confused the maintainer about which one a finding was about. When
both could be meant, name the one you mean: "the AST inliner" / "the
bytecode inliner".

Existing identifiers and old text still say splice - `bc_inline_chunk_splice`,
the `splice_choice` INT site, `-nbi`'s "splice ON/OFF" mode names,
`ValueSpliceOff`, older paragraphs of this file. They are not renamed by
this rule; read "splice" in them as "bytecode inlining", and do not write
the word in anything new.

## ⛔ WHAT A PUSH NEEDS (maintainer-set, 2026-11-06)

**A change to anything that is built, run or read by a test** -
`src/`, `tests/`, `samples/`, `bench/`, `scripts/`, `Makefile`,
`CMakeLists.txt`, `.github/` - is pushed only after a **50% SAMPLE of
the long catalog** is green on that exact commit (maintainer,
2026-11-24 - it was the full catalog until then):

    cmake -S . -B build-claude/ci-int -DINT_TESTS=ON -DGCOV=ON \
          -DVM_HARDENING=ON -DCMAKE_BUILD_TYPE=Debug     # once
    cmake --build build-claude/ci-int -j8
    tests/run --build-root build-claude -t long --sample 50 \
              --bin int-gcov=build-claude/ci-int/mylang

Why a sample: the whole catalog takes about 3h45m on this machine, past
the 2-hour limit one command has here, and running only the fast tests
let CI break too often. CI runs everything on every push, so the goal is
that CI fails RARELY, not never; a CI failure is fixed forward. Each run
draws a fresh seed (printed first), so successive pushes test different
halves; the coverage gates and the small whole-run checks run whole
(tests/README.md, *A sampled run*). Run the whole catalog (no
`--sample`) when the maintainer asks for it, e.g. before a merge to
master - in two invocations if it would pass two hours.

**A DOCS-ONLY change needs no test run and is pushed directly**: every
file it touches is prose that nothing compiles, executes or reads -
`README.md`, `CLAUDE.md`, `tests/CLAUDE.md`, `tests/README.md`,
`plans/`, the Markdown under `docs/`. (Checked 2026-11-06: no test,
tool or build step opens any of them.) One exception:
`docs/myv-format.txt` is a SPEC with a machine check, so a change to it
runs `tests/myv_doc_check` first (seconds; see the format rule above).
A commit that mixes docs with anything else is a code change.

**A change to the CI workflows only (`.github/`, maintainer-set
2026-11-06) is verified by the CI run it triggers**, not by the local
catalog, which never runs a workflow file: push it and watch every
workflow it touches go green. A commit mixing `.github/` with code is a
code change.

## ⛔ NO NEW LANGUAGE FEATURES UNTIL THE TESTS AND THE JIT ARE DONE
## (maintainer-set, 2026-11-02)

The work order, and nothing jumps it:

 1. **STABILIZE THE LANGUAGE** - bugs, crashes, and conflicting behavior
    between engines (RULE 1, RULE 2). Every open language question asked
    so far came from exactly that, not from a wish for a feature.
 2. **FINISH THE INTRUSIVE TESTS (#107, `plans/intrusive-tests.md`)** -
    super powerful tests that are DETERMINISTIC and FAST because each
    one targets a specific code path, not a fuzzer's lucky draw. Return
    to them first after any detour.
 3. **FINISH THE SUSPENDED JIT OPTIMIZATION WORK (#97)**.
 4. Only THEN resume introducing language features.

A language decision the maintainer has taken but that ADDS a feature is
SAVED, not built: it waits in `plans/open-language-questions.md` (with
its sketch in `plans/language-deferred.md`) until step 4. Today that is
question 13 (builtin arity checked at compile time - decided A) and
question 14 (struct methods, class inheritance). Do not start one
because it looks small.

**STRUCT vs CLASS - the line the language keeps (maintainer, 2026-11-02).**
A `struct` is a value type for DATA CONTAINERS and stays super
efficient: explicit field types only (no `var` fields), `opt` only where
it is today (dyn / array / dict / class fields - an `opt` scalar field
would be a nightmare to optimize in the JIT), at most BASIC methods and
nothing more, and never inheritance. A `class` is a proper object, like
C#'s: always heap-allocated, reference-counted, MANAGED and boxed, like
strings and arrays - so inheritance, when it comes, goes there.

## ⛔ INFRASTRUCTURE FIRST, TESTS SECOND, FEATURES/OPTIMIZATIONS LAST
## (maintainer-set, 2026-08-18)

The priority order, always. **Fixing a tool, a script or a test needs
NO approval** — do not ask, do not offer it as an option, do not defer
it to a follow-up task. Fix it, then continue.

**THE INSTRUMENTS IN THIS REPO — the things whose output is treated as
fact, and which must therefore be correct before anything built on
them means anything:**

- **`-vdj`** (disasm.cpp) - what machine code was emitted. Oracle:
  **`scripts/disasmcheck`**, which cross-checks EVERY emitted
  instruction against **objdump** - both the BOUNDARIES (a wrong length
  desynchronises the rest of the fragment), the mnemonics, and EVERY
  OPERAND - register names (GP and xmm) at their encoded width, memory
  base/index/scale/displacement, immediates, targets - read from a
  second dump under **`MYLANG_VDJ_RAW=1`**, which renders operands as
  objdump does (a slot as `[rbx+0x30]`, a temp's real register, digits
  for baked addresses). That is the TOOL rendering differently, not a
  regex in the checker; it is non-reproducible by construction like
  `MYLANG_VDJ_HEX`. The default dump spells a GP register at its
  ENCODED width too (`eax`, `r11d`, `al`, since 2026-10-02 - it used
  to print `rax` for all of them, and `e8` for `r8d`). Its first run
  found the SIB arm dropping an r12 INDEX (100b + REX.X) - right
  mnemonic, wrong address - which every earlier layer passed; plus the
  self-report `DUMP IS UNRELIABLE` and the `-rt` entry
  `jit: -vdj decodes every emitted form, address-free`.
  **⛔ THE SELF-REPORT IS NOT ENOUGH AND CANNOT BE.** It counts `.byte`
  lines - bytes we KNOW we failed on - and says nothing about a
  sequence decoded CONFIDENTLY AND WRONGLY, which is the failure that
  cost weeks (the SIB displacement bug). A decoder cannot check itself.
  On 2026-08-19 the objdump oracle found `F7 /3` (neg) and `F7 /5`
  (imul) missing on 284 corpus sites, printing a placeholder `f7/? rdx`
  that was neither a mnemonic nor a `.byte` - silent to the banner AND
  claiming a length it had not earned. **Every "I do not know" path in
  `decode_one` must end at the single `undecoded:` label**; adding a
  new one that prints a placeholder re-opens the hole. Current status:
  13,268,805 instructions (21,571,485 operands) over the corpus x both
  arenas x 16 pin rotations x 5 pin budgets, ZERO disagreements;
  `--env K=V` adds a configuration (a forced `MYLANG_INT_CHOOSE` pick is
  the only way to reach the xmm8-15 SSE forms - `pxor` was undecoded
  there and in the default run alike until 2026-10-02; the int-enum CI
  job runs three such picks, guarded to still land in r8-r15/xmm8-15).
  `MYLANG_VDJ_HEX=1` puts the raw bytes in the dump, which is what
  makes the check possible.
  **⛔ THE SAME DECODER IS NOW REGTRACK's GROUND TRUTH (2026-10-02):**
  every ASSERTS build decodes every byte the JIT emits
  (`Emitter::trk_scan_writes`) and aborts on an undecodable byte or
  on a general-register write no `wrote()` declared. So a new emitted
  form must be taught to `decode_one` (and `decoded_gp_writes`, if it
  writes implicitly) before any checked build can emit it, and a
  GP-writing raw-byte sequence must call `wrote()` - see
  docs/jit-optimizations.md, *REGTRACK DECODES EVERY EMITTED BYTE*.
  **The tracker's own checks are tested by watching them fire:** a new
  `decoded_gp_writes` row gets an ISA-derived case in
  `regtrack_gp_write_classifier`, and a new `trk_fail` arm a scenario
  in `jit_test_regtrack` plus an expectation row in
  `regtrack_failure_arms` (tests.cpp) - the verdict goes through the
  TESTS sink `g_jit_trk_verdict`, so no correct run reaches it.
- **`-vd`** (disasm.cpp) - what bytecode was emitted. Oracle:
  `myv_round_trip` (a loaded image vs a fresh compile).
- **`-s` / `-a` / `-dti`** - what the optimizers did to the tree.
  Oracle: the `analyze:` `-rt` entry.
- **`scripts/vdjcmp`** - "is my JIT change a pure restructuring?"
  Oracle: a SELF-TEST - one binary against itself must be 124/124.
  **⛔ IT RUNS IN CI NOW (`nets.yml`, the differential job), because
  for one day it was correctly REFUSING every comparison and nobody
  invoked it** (see the `-vdj` reproducibility note below). Two more
  layers cover the same property: `-rt`'s address-free invariant (which
  a new OPERAND FORM once walked straight past) and
  `driver_checks`'s two-process dump comparison.
- **`scripts/regcensus.py`** - how much work is left to free a
  register. Oracle: it DERIVES its accessor list from the source.
- **`bench/run.py`** - is it faster. Oracle: RULE B1, the build-config
  gate, and the machine-speed marker.
- **`MYLANG_JIT_MAXPINS=N`** - cap the JIT's pin budget, so the
  MARGINAL value of one register is a measured number. Oracle: a
  NON-BINDING cap must be a no-op - `N >= jit_pin_budget()` has to
  emit byte-identical code to unset, over the whole corpus. (It is
  NOT the same as `MYLANG_JIT_OFF=cache`, which clears the picks
  AFTER the pick and so leaves the C3/C4a side-outputs derived from
  a full budget.)
- **`MYLANG_JITSTATS`** - which TIER a program's calls actually took.
  Oracle: the counters are bumped from EMITTED code only.
- **`MYLANG_JIT_SPCHECK=1`** (TESTS) - is every emitted CALL reached
  with `rsp % 16 == 0`, as System V requires? It emits `test rsp, 15`
  before each one and reports through `jit_sp_misaligned` with the REAL
  rsp. Oracle: it needs NO MODEL - which is the whole point, since the
  emitter's own `sp_depth`/`sp_mod` model is complete only while every
  rsp-moving emission goes through a `sp_move` seam, and a MISSING seam
  would silence the very check it feeds. `corpus_diff --spcheck` is
  its lane, and it belongs on an **`OPT=1 ASSERTS=0`** build as much as
  a debug one: the first bug it caught was invisible to every checked
  build (see *THE 16-ALIGNMENT RULE* below).
- **`tests/corpus_diff`** - do the engines agree. Oracle: the
  `--levers` / `--cold` / `--xrot` / `--nolowmem` / `--spcheck`
  matrices (several may be given in ONE run; the plain part and the
  tree-walker references then run once).
  **IT IS PARALLEL, AND ITS REPORT IS THE SERIAL ONE (2026-09-27).**
  Every (configuration x program) run is its own process, run up
  front `tests/jobs count` at a time; the report is then printed
  from the saved outputs in the serial order, BYTE-IDENTICAL to the
  one-at-a-time script (checked for every mode on the debug binary:
  `--levers` 419 s -> 30 s). The tree-walker reference runs ONCE per
  flag set, since the serial script never passed the configuration's
  env to it.
  **⛔ IT COMPARED ONLY `tail -3` UNTIL 2026-08-26** - the last THREE
  LINES of each program - so a divergence anywhere earlier was
  INVISIBLE, and the tool answered "28/28 agree" for a binary that
  printed `1 0` where the tree-walker printed `true false`. The
  truncation was only ever meant to keep the DIFF MESSAGE short; it
  compares the WHOLE output now and truncates the printed `diff`
  instead. The re-run over every matrix found nothing else hidden -
  the corpus was clean, the tool simply could not have proved it.
  **A comparison oracle must compare everything it claims to.**
  **⛔ AND THE SAME LESSON HAD A SECOND SHAPE, FOUND 2026-08-28: A
  PROGRAM THAT STOPS COMPILING "AGREES" WITH ITSELF.** The comparison
  is between two ENGINES, and a COMPILE-TIME refusal happens before
  either one runs - so it prints the identical message on both sides
  and reads as perfect agreement. Watched: reopening #115's multi-site
  hole made `tests/functional/25_factory_closure_param.my` fail to
  compile ENTIRELY, and the script still reported 33/33. There is a
  **`compile gate`** now - `-nr` per program, reported and failing on
  its own line. Exit CODE would not have done it: `samples/gcd`
  legitimately exits 1 with a usage message when given no arguments.
  **⛔ AND A THIRD (2026-10-05): A SELF-ASSERTING PROGRAM THAT FAILS IN
  EVERY ENGINE AGREES TOO.** A failed `assert` prints the same error
  and exits 1 everywhere: 58_flit_pinned_rcx asserted a sum built on
  an undefined `int()` and stayed green. A `tests/functional` program
  must now exit 0 in the tree-walker (`FAIL [..] path`, a `samples/`
  program is exempt for gcd's reason). Its first run caught
  `d[0]++` on a dyn int array raising NotLValueEx in every engine
  (63_dyn_incdec.my).
- **`MYLANG_NO_LOWMEM=1`** - refuse the low-address arena, so the
  JIT's REGISTER-form type tags (the shipping configuration wherever
  `MAP_32BIT` is unavailable or fails) are reachable by a test.
  Oracle: `mylang -v` reports `lowmem 0/1`, which the `nolowmem` CI
  lane ASSERTS in both directions before it tests anything - a lane
  that cannot prove it is in the configuration it tests goes vacuous
  the day a default moves.

- **`-dcs`** (calleeset.cpp.h) - WHICH FUNCTION does this call site
  reach. The CALLEE-SET analysis's only possible oracle: the analysis
  changes no answer any program computes, so the five-mode
  differential, `corpus_diff` and every fuzzer are blind to it BY
  CONSTRUCTION (the *Testing an AST TRANSFORM* gap) - the SET is what
  a test must assert, which is why the dump was built in the same
  increment as the analysis and before any consumer. Oracle: the
  `infer: the CALLEE-SET analysis` `-rt` entry, one case per
  constraint form and one per ⊤ SINK, each watched failing against a
  sabotage build. Note ⊥ ("nothing can reach here") and ⊤ ("I do not
  know") are DIFFERENT answers and both are pinned - collapsing them
  is the flaw in `StaticType::finfos` that this replaces.
- **`tests/myv_doc_check`** - is `docs/myv-format.txt` still the
  spec. Oracle: it is written from the DOC, not from serialize.cpp.
- **`scripts/jitprofile.py` + `MYLANG_JIT_MAP=<path>`** - WHICH
  EMITTED INSTRUCTION does the JIT spend its instructions on. It joins
  a per-fragment instruction map, written AT RUNTIME BY THE PROFILED
  PROCESS (so the addresses are the real ones - ASLR and where mmap
  lands make a separate `-vdj` run useless for this), against a
  callgrind `--dump-instr=yes` profile. `--listing` prints a fragment
  in ADDRESS order with each instruction's Ir and a blank line at every
  not-executed gap, which is how you read a hot PATH rather than a hot
  instruction.
  **⛔ IT EXISTED FOR NOBODY UNTIL 2026-08-27, AND THE WHOLE #97 CALL
  ARC WAS COSTED WITHOUT IT** - by counting the emitted sequence BY
  HAND out of `-vdj` and hoping the counted path was the one that ran.
  JIT code lives in an anonymous mapping with no symbols, so callgrind
  put every emitted instruction in one nameless blob; `-vdj` says what
  was EMITTED, never what EXECUTED. Its first run answered in seconds a
  question three sessions had estimated: of 142 Ir per call, 28 are the
  ARGUMENT round trip and 71 are ACTIVATION BOOKKEEPING.
  Oracle: a mandatory join SELF-TEST - mapped + unmapped Ir must equal
  the run's own `summary:` line, and it EXITS 3 when it does not.
  Watched failing: dropping the `calls=` skip (which charges a call
  site its callee's whole subtree) inflates the profile 8x and is
  otherwise completely plausible and completely silent.

**FIX THE TOOL, NOT THE SCRIPT THAT READS IT.** Three cases from this
repo, all found in one week, all the same shape:

 - **the disassembler (2026-08-17/18).** `-vdj` could not decode **5543
   bytes** corpus-wide — six missing opcodes and a SIB decoder that
   never consumed its displacement — and printed confident wrong
   mnemonics rather than admitting it. The first response was to mask
   the symptoms in `vdjcmp` with a sed pipeline plus `setarch -R`.
   The mask was hex-only, #96 step 3 made the values decimal, and from
   that day the script reported **0 identical / 108 differing for every
   comparison** — it had stopped being an oracle and looked exactly
   like a catastrophic change. It also reported a binary as differing
   from ITSELF (31 of 108), which no regex could ever have fixed. The
   fix belonged in `disasm.cpp`; afterwards the comparison script is a
   plain `cmp`;
 - **the register census (2026-08-17).** `regcensus.py`, written
   expressly to count hardcoded register uses, reported **14** for r9
   where the truth is **87** — it could not see `movabs_r9`,
   `cmp_r9_rdx`, `lea_rdi`, `slots_to_arg0`, `store_elem_byte_dil`,
   because the register is in the METHOD NAME. Acting on that number
   put an unsafe register in the JIT pin pool and shipped a wrong
   answer for a day;
 - **`bench/run.py` defaulting to the maintainer's binary** (RULE B1) —
   the same class: a plausible number measured from the wrong subject.

**THE THREE PROPERTIES a MyLang instrument must have**, and where each
already exists so a new one can copy it:

 1. **REPRODUCIBLE.** `-vdj` prints `<int-tag>`/`<addr>`/`<helper>`
    instead of baked pointers, so two runs and two separately-linked
    binaries give identical text (`MYLANG_VDJ_ADDRS=1` for the digits;
    it is a VALUE check, so `=0` means OFF - it was a PRESENCE check
    until 2026-08-29, which made `MYLANG_VDJ_ADDRS=0` turn the masking
    off and read as "the dump is not reproducible", the exact wrong
    conclusion the masking exists to prevent. `MYLANG_VDJ_HEX` too).
    Before that it was not comparable at all.
 2. **IT SAYS WHEN IT DOES NOT KNOW.** `-vdj` counts undecoded bytes
    AND skipped op marks (a mark is an offset the JIT recorded at a
    real instruction boundary, so stepping past one proves the decode
    drifted) and prints a banner. `run.py` prints its
    `mylang : <path>` header and refuses a wrong build config.
 3. **IT SELF-TESTS.** `vdjcmp` compares a binary with ITSELF and
    exits 2 if that is not identical — otherwise it cannot distinguish
    "your change altered the code" from "the tool broke", and it
    reported the second as the first for weeks.

**And the corollary for TESTS of an instrument: watch it fail.** The
`-vdj` coverage check was VACUOUS THREE TIMES before it caught
anything — it counted a bytecode op NAME for its vacuity guard;
`-vdj` is `g_jit_annotate`, not a dump flag, so the dump had no native
section at all; and its programs were all statically typed while the
missing opcode lives in a boxed TYPE CHECK. See *THE VACUOUS-TEST
TRAP*.

**⛔ AND A SABOTAGE HARNESS MUST REBUILD AFTER IT RESTORES — RESTORING
THE SOURCE IS NOT RESTORING THE SUBJECT (2026-08-29).** The
watch-it-fail rule means running a build with the defect reintroduced,
so every such harness ends by putting the source back. That is only
half the job: the BINARY it left behind is still the sabotaged one, and
the next command run against it measures the sabotage.

Watched, and it cost half an hour: a `trap restore EXIT` put
`src/vm.cpp` back after three #121 sabotages and did not rebuild, so
`build-claude/t121/mylang` stayed built from *"the old closure is not
released"*. `corpus_diff` was the next thing run and duly reported
`32/34 agree` with LeakSanitizer traces on the two closure programs —
a completely convincing leak, in a tree that was clean. The tell that
should have come first: `git diff` showed nothing wrong, and a
BASELINE worktree build did not reproduce it.

**Put the rebuild INSIDE the restore function**, not after the last
case, so an early `set -e` exit or an interrupt cannot skip it. Same
family as [[stale-build-lane-wrong-subject]] and RULE B1: before asking
what a measurement means, ask what BINARY produced it.

**⛔ AND A RESTORE THAT KEEPS THE OLD MTIME REBUILDS NOTHING
(2026-10-06).** Restoring from a copy with `cp -p` / Python's
`shutil.copy2` puts back the backup's OLD modification time, older than
the sabotaged object - so `make` sees the object as up to date, the
"restore rebuild" is a no-op, and the sabotage stays in the binary. Every
later case then runs on a binary carrying the earlier ones: a 14-case run
reported 13 caught, and at least three of those verdicts were caused by a
leftover from a previous case, not their own defect. Restore with a plain
copy and touch the file. **And give the harness a CONTROL**: after the
restore rebuild, run the same check again and require it to PASS - that
is the only proof the restore reached the binary, and it is what exposed
this one (a tree-walker failure after a codegen-only edit).

**⛔ AND AN ABORT IS A FAILURE THE SUMMARY LINES NEVER PRINT
(2026-10-08).** A harness that decides "caught" by counting the suite's
`FAIL` summary lines reads a sabotage that ABORTS the run (an
`ML_CHECK`, an `ML_VM_CHECK`, a SIGSEGV) as zero failures - the suite
never reached its summary. Two of a step-3 run's sabotages were
reported "not caught" that way while both aborted with rc 134. Record
the EXIT CODE beside the count, and treat a non-zero one as caught.

**⛔⛔ AND `git checkout -- <file>` IN A HARNESS DESTROYS THE
UNCOMMITTED WORK IN THAT FILE. COMMIT BEFORE YOU SABOTAGE (2026-08-29,
the same day, in the same session).** Every such harness restores with
`git checkout --`, which is correct only if the file was CLEAN when it
started. During #123 it was not: `src/jit.cpp` held the whole
uncommitted GP change, the harness's `trap restore EXIT` fired when the
run timed out, and one command erased it. It was recoverable only
because every edit happened to be replayable from this session's
transcript — the exact luck the FORBIDDEN-COMMANDS rule says not to
rely on.

`git checkout --`, `git restore`, `git reset --hard` and
`git stash drop` are already FORBIDDEN as a way to "get back to green";
what this adds is that a HARNESS runs them too, at a moment you are not
watching. So the order is not optional:

    1. commit the work (broken is fine — that is the whole point)
    2. THEN run the harness that sabotages and restores

A harness may also `cp` the file aside and restore from the copy
instead, which removes the hazard entirely and costs one line.

## What this is

MyLang is an educational, dynamically-typed scripting language (C-looking
syntax, Python-ish
semantics) implemented as a tree-walking interpreter in portable C++17. It has
**no dependencies**
beyond the standard library, including for its tests. The single `mylang`
executable both compiles
(lex + parse + const-fold) and runs scripts. Author's goal was to have fun
writing a recursive-descent
parser; correctness and clarity matter more than raw speed, though performance
shaped several core
design choices (see the value model below).

## Build & run

```
make -j                    # release build (-O3) -> build/mylang
make -j TESTS=1 OPT=0      # debug build, unit tests compiled in (for -rt)
make -j BUILD_DIR=other    # out-of-tree build
make clean
```

> **⛔ CLAUDE BUILDS ONLY UNDER `build-claude/` (maintainer rule,
> 2026-07-26).** Every build Claude makes goes in a subdirectory of
> `build-claude/` — e.g. `make -j BUILD_DIR=build-claude/release`,
> `BUILD_DIR=build-claude/dbg`, `BUILD_DIR=build-claude/meas-<sha>` — NEVER
> in `build/`, `build-rel/`, or any other top-level directory. The
> maintainer's own build dirs (whatever he creates: `build`, `build-rel`,
> ...) are OFF-LIMITS: never build into or measure with them (for
> DELETING `build/`, see the mandatory pre-benchmark step below — the
> maintainer's 2026-08-12 instruction, which overrides the older
> "never delete" wording for that one case).
>
> ## ⛔⛔ RULE B1 — NEVER BENCHMARK THE MAINTAINER'S BINARY ⛔⛔
> ### (maintainer-set 2026-08-12, after it produced two invalid runs)
>
> **`bench/run.py` DEFAULTS `--mylang` TO `build/mylang` — THE
> MAINTAINER'S BINARY, NOT YOURS.** A bare `python3 bench/run.py` does
> NOT measure your change. It silently measures HIS build, at whatever
> commit he last compiled, and prints a plausible geomean you will then
> report as your result. That happened on 2026-08-12: two full-suite
> runs and a reported "post-flip 2.514x" were all his binary. The
> maintainer's words: *"it's truly unacceptable."*
>
> **THE TWO MANDATORY STEPS, BOTH REQUIRED, EVERY TIME:**
>
> 1. **DELETE `build/` BEFORE ANY PERFORMANCE RUN** — `rm -rf build`.
>    This is the maintainer's explicit instruction and it OVERRIDES the
>    "never delete his build dirs" clause above for this one purpose.
>    The point is FAIL-FAST: with `build/` gone, a forgotten `--mylang`
>    makes run.py die immediately instead of quietly timing the wrong
>    program. He rebuilds his own tree when he wants it; a silent wrong
>    number costs far more than his rebuild.
> 2. **PASS `--mylang build-claude/<lane>/mylang` EXPLICITLY** (and
>    `--baseline` likewise, when comparing). Never rely on the default.
>
> **AND CHECK THE HEADER.** run.py prints one line - `mylang : <path>` -
> as its first output. READ IT before quoting any number from that run.
> If it does not name a `build-claude/` path, the run is INVALID: throw
> the numbers away, do not "sanity-check" them, do not report them.
>
> This is restated at the benchmark sections below on purpose. It is the
> easiest mistake in the repo to make and the hardest to notice, because
> the wrong answer looks exactly like the right one.
> Name the lanes descriptively and DELETE throwaway measurement lanes when
> the measurement is done — 40+ stale `build-meas*` dirs once littered the
> repo root, which is what triggered this rule. Standard lanes:
> `build-claude/release` (plain `make OPT=1` — the ONLY binary to
> benchmark), `build-claude/dbg` (gcc `TESTS=1 OPT=0`, ASan+UBSan),
> `build-claude/clang` (`CXX=clang++ TESTS=1 OPT=0`),
> `build-claude/rel-hard` (`TESTS=1 OPT=1 VM_HARDENING=1` — tests only,
> never benchmarked). **`tests/run` builds too, and its default root is
> `build-tests/` (the maintainer's): Claude runs it with
> `--build-root build-claude`.**

`OPT` defaults to 1 (`-O3`); `OPT=0` drops it. `TESTS=1` adds `-DTESTS`, which
is what compiles the
`-rt` suite into the binary. Base flags:
`-std=c++17 -Wall -Wextra -Wno-unused-parameter
-fwrapv`. The Makefile auto-generates header dependencies under
`$(BUILD_DIR)/.d/` - PER BUILD DIR since 2026-09-27: a shared top-level
`.d/` was rewritten by every lane, so two lanes building at once
(`tests/run` does exactly that) raced on the `.Td` temp file and left
each other's object named in the surviving `.d`, silently dropping a
lane's header dependencies. **And each `.d` names its object under
EVERY spelling of the path - as given, absolute, and relative to the
repo (`DEPFLAGS`, 2026-09-28; the first fix named only two, and a .d
an absolute build wrote then held the absolute form alone):**
`tests/run` builds a lane with an ABSOLUTE `BUILD_DIR`, a hand build of the
same lane passes a relative one, and a `.d` whose target string differs
from the object make is asked for matches nothing - every header change
was silently ignored for that lane, and a stale `serialize.o` kept the
old opcode count and refused every image holding a new opcode as
"corrupt". **And the Makefile makes `BUILD_DIR` absolute before using
it (2026-10-10):** "relative to the repo" means relative to make's
CURDIR, so a `.d` written by a build run from ANOTHER directory (a copy
of the tree building into this lane) held only absolute spellings, and
the next relative build missed every header again - a stale
`backtrace.o` against a grown `ParamDesc`, an ASan heap-buffer-overflow
in every compile. Every target is now requested by its absolute name,
which every `.d` holds. After a header change, a surprising result from
a lane `tests/run` also builds is still a reason to `make clean` that
lane first.

**⛔ DEBUG INFO IS OFF BY DEFAULT — `DEBUG_INFO` (default 0, EVERY build
type, both build systems; maintainer-set 2026-08-26).** The `-ggdb` that
used to sit in the base flags multiplied the binary's size >10x
(a debug+TESTS build: 155MB -> 12MB) for information unused in most
builds — pure disk wear. `make DEBUG_INFO=1` (CMake `-DDEBUG_INFO=ON`)
restores it; pass it whenever you want a debugger, a SYMBOLIZED
sanitizer report, or line-accurate callgrind attribution (a bare
address-only ASan trace is the tell that you forgot). On the CMake side
the OFF default also strips the `-g`/`/Zi` that CMake's own
Debug/RelWithDebInfo per-config defaults inject. The `dbginfo` CI lane
(linux.yml) builds `DEBUG_INFO=1` on both build systems and asserts the
ELF's `.debug_info` in BOTH directions (present with the flag, absent
without), so neither configuration can rot.

**LTO is on by default for optimized builds.** `LTO` defaults to `OPT`, so a
release build links with `-flto=auto` (added to `BASE_FLAGS`, which the link
line passes too) — ~7% smaller binary and ~8-9% faster on `bench/`. It works on
both GCC and clang and is verified to keep `-rt` green. Build with `LTO=0` to
disable (e.g. for a faster/debuggable link); an `OPT=0` build is non-LTO anyway.

**⛔ `LTO=0` IS A LANE, NOT A FOOTNOTE — AND IT CARRIES DIAGNOSTICS LTO
CANNOT (2026-08-17).** Because `LTO` defaults to `OPT`, every optimized
build anywhere — CI included — was an LTO build, so `make OPT=1 LTO=0` was
compiled by nobody and had been BROKEN for a day before anyone tried it.
The break was not cosmetic: **GCC's `-Wclobbered` needs the ordinary
per-TU pipeline to see a whole function at compile time, so an LTO build
is SILENT about it**, and what it was silent about was real UB —
`jit_str_probe_verify` read a non-`volatile` local after `siglongjmp`
(indeterminate per C17 7.13.2.1p3), so a faulting probe could have
reported SUCCESS and the JIT would have baked a `std::string` layout the
toolchain does not have. The `lto0` job in `.github/workflows/linux.yml`
(both compilers, Makefile + CMake, `-rt` + `driver_checks` +
`system_smoke`) exists to keep that closed. It ASSERTS `mylang -v`
reports `lto 0` before testing, so the lane cannot go vacuous if a
default changes — and for that to be possible on the CMake side,
**CMake now defines `ML_LTO` too** (a per-config generator expression
tracking the OUTCOME of `check_ipo_supported`, not the request; a CMake
build used to answer `lto unknown`). **A warning that only one build
configuration can see is a warning nobody sees.**

**⛔ AND IT CUTS BOTH WAYS: THE LTO BUILD SEES WARNINGS THE PER-TU ONE
CANNOT, SO A GREEN `make -c` DOES NOT MEAN A GREEN LINK (2026-08-25).**
`-Werror` fires at **lto1**, i.e. during the LINK, on code the LTRANS
inliner assembled — so the failure names a line in a file that compiled
silently minutes earlier. The first instance: `TypeFunc::clone` read
`func.capture_slots.empty()` through a handle obtained from
`EvalValue::get<T>() const`, which returns a **COPY** — the temporary's
`~intrusive_ptr` inlines `release()` -> `delete` -> the POOLED
`operator delete`, which writes the freelist link over the object's
first 8 bytes and ends its lifetime. GCC cannot prove the count never
reaches 0, so the read after it is "may be used uninitialized"; the
plain `-O3` compile of types.cpp inlines the free differently and says
nothing. **The idiom, not a suppression: read a handle you only borrow
with `get_ref<T>()`** (no retain/release pair, no phantom free before
the read — `TypeDict::clone` already did). When a link-only warning
appears, reproduce it with the LINK STEP ALONE (the objects are already
built: ~3 min vs a full rebuild) and add `-Wno-error
-fopt-info-inline-optimized=FILE` to see what the inliner put there.

**Sanitizers default on for debug builds.** `ASAN` and `UBSAN` (AddressSanitizer
/ UndefinedBehaviorSanitizer) both default to **on when `OPT=0`** and **off when
`OPT=1`**, and either can be forced: `make ASAN=0` (debug, no ASan),
`make OPT=1 UBSAN=1` (sanitized release). The flags go into `BASE_FLAGS` so they
reach the compile and link lines. UBSan is configured `-fno-sanitize=signed-
integer-overflow`, because the codebase relies on `-fwrapv` wraparound (that
overflow is *defined* here, not a bug); it also runs with
`-fno-sanitize-recover=undefined`, so a UBSan finding **aborts** (non-zero exit)
instead of diagnose-and-continue — otherwise a real UB could print and still
exit 0 past CI's exit-code check. `-fno-omit-frame-pointer` is added whenever
either sanitizer is on. `-rt` is verified green under both.

**Intrusive tests: `INT_TESTS` (default 0; CMake `-DINT_TESTS=ON`, #107).**
The test build that may instrument EVERY pipeline stage - observers,
per-site forcing switches, decision perturbers, test-only builtins - all
behind `#ifdef INT_TESTS`, so a shipping or a plain `TESTS=1` build is
unchanged. It IMPLIES `TESTS` (defs.h `#error`s on a hand-rolled
`-DINT_TESTS` without it). **It is never a measurement subject:**
`mylang -v` reports `int_tests 0/1` in every build, `bench/run.py`
REFUSES a binary reporting `int_tests 1`, and the intrusive runner will
refuse one reporting `0` (`driver_checks` pins the line; set
`MYLANG_EXPECT_INT_TESTS=1` when running it on an INT lane). Design and
phases: `plans/intrusive-tests.md` - READ IT before adding a hook.
**A site is one row of `src/intsites.h` plus one `ML_INT(site, ...)`
line**, its payload typed and pointer-free (an event must print the same
on every run); `tests/int_run BIN` runs `-rt`, every `tests/int/*.my`
under both engines, and the SITE CENSUS - a site no run reaches FAILS, so
add a site together with the test that reaches it (a site counts only when
a test READS it through `int_*` - reaching it and asserting nothing checks
nothing). **`--gcov` (a `GCOV=1` INT build) measures the coverage
universe** (plan section 9): branch outcomes + MC/DC conditions (GCC >= 14,
`-fcondition-coverage`) + sites, per TEST UNIT (`-rt`, each `tests/int`
program), named `file:function:+offset` so an edit elsewhere renames
nothing. Two checks: every unit OWNS an element no other covers (else it
is redundant and goes), and uncovered elements stay under the per-compiler
floor in `tests/int/coverage-floor.txt` - a ratchet, lowered when tests
cover more, NEVER raised to let a change land. Mark a genuinely
unreachable line `INT-COV-EXEMPT: reason`. **A coverage build defaults
UBSan OFF** (both build systems): its check on every variable shift and
bounded access is a branch gcov counts and no input can take - 5,198
such edges were in the universe until 2026-10-02. **And it compiles the
assertions out** (`ML_COVERAGE=1`, both build systems, 2026-11-07):
`ML_CHECK` / `ML_CHECK_MSG` / `ML_VM_CHECK` name their condition in an
unevaluated `sizeof` - no code, no branch - while NDEBUG stays off, so
REGTRACK, the teardown proof and the verifier still run and are still
measured. A failure arm no correct run may take is the same kind of edge,
and an always-inline helper's check (`Frame::at`'s bounds) charged one to
every call site: 8,385 elements left the universe (123,177 -> 114,792).
**And it emits every `ML_ALWAYS_INLINE` helper once, out of line**
(defs.h, 2026-11-07): forced inline, each caller had its own copy of the
helper's branches, so a decision reached through one opcode's handler was
uncovered in the eighty others (`read_int_slot`'s bool arm alone was 87
elements) - about 4,600 more left the universe (114,835 -> 110,154,
uncovered 19,891 -> 17,363 with that day's units).
`mylang -v` says `coverage 1` and `asserts 0`. `ML_UNTRUSTED_CHECK` stays
in (a hostile image takes its failure arm), and so does a raw `assert` -
product code uses ML_CHECK. **`tests/driver_checks` is a unit too**
(2026-11-07): the CLI driver's code is measured by the test that checks
it. The universe is the PRODUCT: `tests.cpp`, the INT core and every INT
helper (NAME IT `int_*` / `jit_int_*` / `bc_int_*`, or its branches
count) are outside it, and so
are the lines of an `ML_INT(...)` / `ML_INT_ONLY(...)` call inside a
product function (keep an INT-only condition INSIDE the macro) and
every test-only `#ifdef TESTS` / `#ifdef INT_TESTS` region of a product
file (since 2026-11-11 - selftests, oracles and counter bumps no shipped
build compiles were 512 uncovered elements; `tests/mutate` already
skipped them), and the second outcome of a `catch (Exception &)`
handler's type test - an exception that is not an `Exception`, which
the product never throws: gcov counts it as an ordinary branch, and 106
uncovered elements were nothing else (`root_catch_lines`, 2026-11-13).
A test
program's header picks its runs: `# INT-ENGINES: default` for a codegen or
JIT decision (the tree-walker never runs those passes),
`# INT-CONFIGS: default ; MYLANG_JIT_OFF=lsra` for several environments.
An engine is a name from `ENGINE_FLAGS` (int_run: `default`, `tw`,
`nj`, `vm`, `nbi`, `noopt` = `--no-opt all`, `nc` = `-nc`, `ni` = `-ni`),
two joined with `+` (`nbi+nj`); the engines of one configuration must
print the same stdout.
A unit whose header says `# INT-SOURCE: ../functional/NAME.my` RUNS that
program under its own headers: a functional test counted as a coverage
unit without a second copy (the census pass runs tests/functional too, but
only units count toward the universe). `driver_checks` compiles every
functional program (the image round trip), so such a unit must own what
RUNNING the program reaches.
**`tests/int/repl/*.session` are REPL units:** each is fed to `--repl`
on stdin under a fresh `HOME` and must print exactly its `.expected`, nothing
on stderr - the interactive front end (input loop, history, the line
editor's off-TTY path), which `-rt`'s REPL tests never reach because
they drive `ReplEngine` directly. They came from `repl_fuzz`
(2026-10-04: 24 of its CI sessions reached 365 elements nothing else
did); `int_run --update-repl` rewrites the `.expected` files (not
`.out`: .gitignore drops that extension).
**`tests/int/tty/*.keys` are TERMINAL units:** the same REPL typed on
a pseudo-terminal, one input per line, once the REPL waits for a key in
raw mode, and compared byte for byte with `.expected` - the line editor's
TTY half (raw mode, repaint, completion, the Ctrl-R pane, paste), which
nothing else can reach. Linux only; tests/CLAUDE.md has the rules.
**A pass that may discard and redo its work records inside an
`ML_INT_DEFER` scope** (the JIT's retry label has one): a discarded
attempt then records nothing. The `int_*` builtins
sort AFTER every other builtin, so an INT build moves no builtin slot;
the `int` job in `nets.yml` checks the INT build emits byte-identical
`-vdj` to a `TESTS` build (`vdjcmp`) - an instrumented point may only
READ the state it reports.
**THE DECISION ENUMERATOR (P3, `tests/int_enum`).** A heuristic with
several LEGAL answers asks `int_choose(key, n, dflt)` (inttest.h) and
records a `reg_choice` instance; `MYLANG_INT_CHOOSE=key=idx` forces an
alternative, and tier 1 re-runs every program once per alternative of
every instance, requiring the tree-walker's stdout, stderr AND exit
code (RULE 2 - a caret or backtrace is observable). Ten sites today:
`reg_choice` (every register pick), `pin_budget` (a run's pin cap),
`spill_choice` (which piece loses its register in the linear scan's
pressure contest) and `flit_choice` (the float literal pool: its cost
gate, and each literal it would hold), keyed by RUN (`<fn>@<begin
pc>/...`); `splice_choice` (the bytecode inlining of a site) and
`inline_choice` (an AST inline), keyed by CALL SITE
(`<caller>/splice@L:C`, `<caller>/inline@L:C`) - declining is always
legal, so each decline is RULE 2 checked at that one site; and
`unroll_choice` (a pure tree-recursive function's unroll depth, any of
0..REC_UNROLL_MAX, keyed `<fn>/unroll` - the instance, `fib$0`, is the
one that runs); and `frameless_choice` (a call site the JIT would make
frameless takes the general push instead, keyed `frameless@L:C`, asked
inside `jit_frameless_candidates` so every consumer of that predicate
gets the same answer); and `decline_choice` (P7, THE PER-SITE FORCING
SWEEP: every guarded tier's decline - each `decline_jump`, each
reference check's helper arm, an inline-cache guard's miss - can be forced for ONE site, keyed
`<run>/<guard>@<pc>#<k>`; a forced `jcc` is followed by its inverse to
the same pad, so the emitter still sees a conditional jump). 33 of the
50 decline reasons are taken by no corpus program on its own; the
sweep is the only thing that runs those slow tiers; and `island_choice`
(a function body's model-flip CONTAINER, keyed `island:<fn>/all`: every
op the island list admits runs as an interpreted island inside one
native container - dead on real code since every such op went native,
so this is the only thing that runs `jit_try_container` and
`jit_exec_block`; its first run found that a container cannot hold a
try region, which it declines now). Every enumerator
run has the OBJECT CENSUS on, so a leak is a stderr difference. Watched:
a retain before the slice-element decline (balanced on the fast path)
leaks on 10 forced declines in 6 programs, with `-rt` and every
default run green. **Correctness must
not depend on which legal register the allocator picks** - its first
run found five JIT bugs the default picks never reach. Tiers 2 and 3
run TWO decisions at once within a SCOPE (keys sharing the prefix before
the last `/`): `--tier 2` every combination of each scope with at most
512 of them (~3k runs, seconds - CI, every push), `--tier 3` a
deterministic greedy covering array of every non-default value pair of
each larger scope (~110k runs, ~6 min here, ~10x on a hosted runner -
`int-deep.yml`, on demand); a failing row is reduced to a minimal
vector. Watched: without the call epilogue's float-pool restore, tier 1
fails 4 corpus programs, tier 2 one, tier 3 eleven (most invisible to
tier 1), each reduced to a 2-4 decision vector. Run it on the
FAST lane: `make OPT=1 ASSERTS=1 LTO=0 TESTS=1 INT_TESTS=1
BUILD_DIR=build-claude/int-rel` (the whole functional corpus in ~40 s).
A hook in a product function must be `noexcept` and allocate nothing
the product sees: `int_enumerate` added an exception edge to every
`take()` caller and the coverage gate counted it as a new branch.
**VALUE CLASSES (plan 9.1, 2026-10-04).** A declared BOUNDARY of an
operation - a shift by 64, an index of -1 or of len, INT_MIN / -1, an
empty array - is a row of `ML_INT_VCLASSES` (intsites.h), counted by a
noexcept `int_vc_*` classifier (through `ML_INT_ONLY`) where the
operation is defined for the reference engine: the shared helper when
there is one, else the tree-walker. `int_run` fails on a class no run
exercises and, with `--gcov`, counts each as a `vc:` coverage element.
A new class comes with its recording point AND a `tests/int` assertion
of its result FROM THE README; if the README is silent on that
boundary it gains the rule first - the spec is the oracle, and a
boundary it does not state cannot be checked (rules added that way:
the sign of `/` and `%`, negative indexes, `pop`/`top`/`join` on an empty
array, slice clamping for arrays, float division by zero, how a NaN and
-0.0 print, `int()` of a float with no int value, `range()`'s elements,
what string `int()` / `float()` accept, `str(f, d)`'s digit range and
tie rounding, the literal limits). The float family's
first run found three real defects: `-x` of 0.0 was +0.0 in the VM and
JIT (codegen lowered it to `0.0 - x`; it is `-0.0 - x` now), `int()` of
NaN / inf / an out-of-range float was an undefined C++ cast (it throws
`InvalidValueEx` - two tests had asserted the x86 result), and a NaN
printed `-nan` or `nan` by platform (always `nan` now). The range /
text / literal families (2026-10-05, 127 classes) found four more:
`range()` stepped `i += step` past the end, so a step that carried the
value past an int limit WRAPPED below the end again and never stopped (it
counts its elements first now); `int(s)` / `float(s)` read a C PREFIX
(`int("3.7")` was 3) - the whole string is the number now, InvalidValueEx
otherwise; glibc's strtod reports a subnormal as a range error, so the
smallest double was an unwritable literal; and `1E5` was an invalid token
while `float("1E5")` read it. **`numtext.h` is the ONE reading of a number
as text** - the parser's literals and `int()` / `float()` share it, so
the two cannot drift again. Its float range rule is the maintainer's
hybrid: out of range is a compile error when the value is known at
compile time (a literal, or `float()` const-evaluated - the builtin asks
`ctx->in_const_eval()`) and rounds to inf / a signed zero at run time.
**THE OBJECT CENSUS (P4, 2026-10-03).** Each pooled heap object kind
(str, arr, dict, struct, func, exc, box) is counted at its class `operator
new/delete` in an INT build (`ML_POOL_NEW_DELETE_K`, poolalloc.h - the
plain macro elsewhere); `int_live(kind)` reads a count, and with
`MYLANG_INT_CENSUS=1` a process prints `census LEAK <kind> base B end E`
for any kind not back at its baseline (marked in `main` after
`parse_args`; checked after `main`'s locals die, before any static
destructor; an `exit()` ending prints `census skipped (exit)`).
`int_run` fails on a LEAK line in every tests/int run and over the
corpus under both engines. Pooled memory is reachable from the pool's
free lists, so LeakSanitizer cannot see such a leak - this can (watched:
a frame release that dropped closures without releasing them). A
`VmProgram` now erases its function chunks from the process-global
chunk map when destroyed (they kept their constants alive past the
program). **THE VM STATE CHECKER runs on EVERY op of EVERY INT run**
(`int_vm_state_check`, at each dispatch in vm.cpp - no switch, since a
runtime switch would leave a never-taken branch at every `VM_NEXT`): a
slot not in the chunk's `ref_slots` holding a reference, or a `borrowed`
slot holding no reference or a slice, aborts with `INT-VMSTATE: <fn>, pc
N, slot S: ...` at the op that caused it. Watched: removing the catch
bind slots from `ref_slots` (the #78 step D gap) is caught at its pc,
where an assert-on, hardening-off run printed the right answer. It also
checks PROVEN TYPES (our own bytecode only - a loaded image's proofs are
input): a typed or C3-proven parameter holds its scalar (or `none` when
`opt`) at every op of its body (`Chunk::int_param_kinds`, INT-only, last
in the struct, stamped by both drivers), and the dst of the op just run
holds the one kind that op writes (`int_op_result_kind`, a short list;
read at the fall-through successor in the same frame, since an op that
raised skipped its write). Watched: a bind that stops widening an int
into a `float` param, and CmpIntV writing an int, each abort by name.
And SLICES (`SharedArrayObj::int_slice_fault`): a slice in a slot is
registered in its storage's set with its window inside the storage, the
`has_slices` mirror matches the set, and every registered view is a
slice of that storage. Watched: a copy-assign that skips the
registration, and an overwrite that skips the unregistration, each
abort at their op. And REFCOUNTS: no object counts fewer handles than
the owning (non-borrowed) slots of the frame holding it - watched: a
MoveV that copies a reference without a retain. (The borrowed byte is
checked on listed slots only: a frameless window leaves a scalar
parameter's tail unwritten, W5, and only release scans read it.) A
hook in the dispatch loop must be `noexcept` (an exception edge per
dispatch is a coverage-universe branch) and named `int_*`.
**THE JIT PROBE (P5): with `MYLANG_INT_PROBE=1` the same slot checks
(`int_slots_fault`, vm.h) run INSIDE NATIVE CODE, at every op boundary
of every fragment.** The emitter puts a 7-byte `call [abs32]` there (the
cell is in the low arena; no arena, no probes); `jit_int_probe_stub`
saves all 15 GPRs, the flags and xmm0-15, aligns the stack and calls
`jit_int_probe_check`, which finds the probe's record by its return
address and checks the slots whose memory is authoritative at that pc -
a pin, a spill home, a type-elided slot, a `ret_unflushed` slot and a
W3-poisoned one are skipped. The call goes AROUND every self-accounting
seam (the call seam, the rsp model, the bets, `wrote()`), so it changes
no decision, and `int_run` checks exactly that: the probed `-vdj`, its
`call [<addr>]` lines dropped and every byte offset masked, must equal
the plain `-vdj` (a plain dump holding such a line fails as ambiguous).
`int_run` turns the probe on for every tests/int run and the corpus
pass (whose probed engines must also print what `-tw` prints), and
fails if no probe ran; `-rt` runs without it (its shape tests read the
dump). No emitted code addresses below `rsp` (`load_rsp_disp` asserts
it), so the probe's return address clobbers nothing. Watched: the stub
clobbering xmm3 changes 8 corpus outputs; one extra emitted byte per
probe fails the invisibility check on 63 programs; a frameless site
borrowing a SLICE (the W5 decline removed) aborts 55_regcall at the
callee's entry, where the unprobed run and the VM checker see nothing.
NOT done: comparing a pinned register with what its slot would hold -
there is no shadow value to compare it with.
**THE CHUNK HOOK (P6, inttest.h): `IntHookScope h(IntStage::pre_splice,
fn)` hands a C++ `-rt` test every chunk codegen produced, by function
name, before the bytecode inliner snapshots any of them; `post_splice`
hands it the inliner's output before the JIT.** A test EDITS a real
compiled chunk to build a shape codegen never emits - prefer
retargeting an operand over inserting an instruction, which would shift
every pc-keyed table - and READS the verdict off `post_splice` rather
than off a counter (a counter also counts the program's other sites).
`int_splice_gates` reaches the three step-1 gates no program can (a
staging temp live after the call, a body reading its returned slot
first, a call whose dst is its callee slot); removing any one gate now
fails it, and nothing else.
**SELECTION AND REDUCTION (P8, `tests/int_select`, offline - not
CI):** on a GCOV INT build, every candidate (program x configuration,
`-rt` with `--with-rt`) runs once - in parallel, each under its own
`GCOV_PREFIX` tree with the objects symlinked beside its counters - and
is EXCLUDED unless it prints what `-tw` prints; then a greedy +
removal-pass IRREDUNDANT cover of everything reached, with the
ownership table (each selected test owns an element no other covers,
checked). `--shrink NAME` ddmin-reduces a selected `.my` while it keeps
its owned elements, its exit code and its agreement with `-tw` (so a
program's own asserts may go - the tree-walker is the oracle); NAME may
be a PROGRAM, which then keeps what it owns under EVERY configuration it
was selected for, and several shrink side by side. The default
configurations include the four `nested_fuzz` runs (`-nbi`, `-nbi -nj`,
`--no-opt all`, `-tw --no-opt all`) - the only route to the code behind
those flags. Coverage is collected in worker PROCESSES: parsing gcov's
JSON is pure Python, and on the candidate threads the GIL made the pass
~10x slower. First run (2026-10-03): 521 candidates reach 81,332
elements; 64 tests cover them all, 83 s of runs against 210 s, and
`-rt` alone owns 25,962.
**EVERY TEST TOOL THAT CAN RUN FOR MORE THAN A MINUTE SERVES ITS
PROGRESS (maintainer-set, 2026-10-04), and `tests/testctl` with no
arguments lists them all**, one row each: the PERCENTAGE, done/total,
phase, elapsed, ETA, failures, what it is on now (`testctl watch`
refreshes it; `status [RUN]` is the full JSON, whose `percent` field is
the obvious one). Two server kinds in `tests/lib/testrun.py`: a `Run`
(independent ordered items: heartbeat, the control socket, stop / pause
/ `jobs N`, resume by a low-water-mark token - int_enum, int_select's
exploration, mutate) and a `Monitor` (sequential phases or a loop: the
same socket, heartbeat line and status fields, fed by the tool's
`advance()` / `phase()`, `status` only - int_run, nested_fuzz, myv_fuzz,
repl_fuzz, norec_enum, norec_sweep, bt_oracle, disasmcheck,
int_select's shrink, mutate's setup, tests/run). A SHELL tool runs
`tests/testmon` beside it, which counts its result files
(corpus_diff). A new long tool gets one of the three; the heartbeat
lines are the CI log's view of the same numbers.

**Assertions: `ASSERTS` (default 1).** The C `assert()` + the project's
`ML_CHECK()` invariant net (see *Invariants & hazards*) are **on for every build
type** (debug AND release), so every build and CI lane exercises them. With
`ASSERTS` on the build also enables libstdc++ container hardening
(`-D_GLIBCXX_ASSERTIONS`, ABI-safe; the libc++ analog is set per-OS in CI).
`make ASSERTS=0` defines `-DNDEBUG`, compiling all of that away — use it on an
optimized build to measure the assertion overhead, e.g. `make OPT=1 ASSERTS=0`
vs the default `make OPT=1`. **`RECYCLE` (default 0):** `make RECYCLE=1 TESTS=1`
builds the adversarial node allocator (see *Invariants & hazards*).

**Warnings-as-errors: `WERROR` (default 1).** Every build (both build systems,
every type, ALL THREE compilers) treats a warning as an ERROR, so a warning
CANNOT be pushed — it fails the build and must be addressed (see the warning
rule under *Conventions*). GCC/Clang get `-Werror`; MSVC gets `/WX` (its CMake
default level is `/W3`). CMake also gains the Makefile's `-Wall -Wextra
-Wno-unused-parameter` for GCC/Clang (it set none before, so CI was laxer than a
local build — that gap is why the MSVC narrowing/`getenv` warnings accumulated
unnoticed). `make WERROR=0` (or CMake `-DWERROR=OFF`) opts out for a
work-in-progress build.

**VM hardening: `VM_HARDENING` (default = debug).** The heavy per-op VM
invariants (`ML_VM_CHECK`, `defs.h`) — a **frame-slot bounds check on every
register access** (`Frame::at`) plus an **operand type-tag check** in the VM's
int/float readers — are too hot for a normal release (a compare per register
access), so they default **ON for a debug build (`OPT=0`) and OFF for a release
(`OPT=1`)**. `make VM_HARDENING=1` forces them on; **CI turns them ON in the
*release* lanes** (`-DVM_HARDENING=ON`), so a CI release runs with far more
safety than a local one — a layout-dependent VM UB (a bad slot index reading an
unconstructed/out-of-range `LValue` → a garbage type pointer → a crash only on
some toolchains) fails as a **loud, located `ML_VM_CHECK` assertion** instead of
a mystery segfault. Still gated by `ASSERTS` (a no-op under `NDEBUG`). CMake:
`-DVM_HARDENING=ON/OFF` (default follows the build type). See *Invariants &
hazards*.

**THE JIT / VM OPTIMIZATION RECORD LIVES IN `docs/jit-optimizations.md`.**
Everything the native tier and the VM's op set are made of - the register
pools (N5/C2a/C2b) and the literal pool, the forwarding levers (A, C4a-ii,
C4b), the type-store elisions (C3), the loop hoisting and versioning family
(C1a-e), the struct baked layout and its guard elisions (C4d/C4e/C5), the
call protocol (lever 1, M5a/b/c), delete-originals (#56), the exception path
(#74/#78/#80/#82/#88), the element-store tiers (#92-#96), the specialized
arithmetic (B1/B2) and the fusions (E4, #9) - is recorded there, one entry
per change, with its measurement, its soundness guard, and its sabotage
result. **READ THE RELEVANT ENTRY BEFORE CHANGING ITS SUBSYSTEM**; each one
documents a trap that cost real time to find. The `-vd`/`-vdj` dumps and the
lever kill switches (`MYLANG_JIT_OFF`, `MYLANG_JIT_FORCE`, `MYLANG_JIT_COLD`)
are described there too.

**`MYLANG_JITSTATS=1` answers "which TIER did this program's calls actually
take?"** — the emitted-code counters, printed after a script run (a
**`TESTS=1` build only**; the bumps are `#ifdef TESTS`, and it says so
rather than print zeros in a release). It exists because the counters were
readable only from inside `-rt`, so that question could be asked of a
hand-written probe and of nothing else — which is exactly how a per-call
cost came to be quoted for a path most real calls turned out to skip, and
then how the OPPOSITE error was caught: the recorded finding "recursion
never reaches the inline push" stayed in the plan for two days after the
increments that made it false. **Re-measure reach after any change to a
tier's GATES, not just its body.**

**⛔ AND MEASURE REACH IN THE CONFIGURATION YOU MEASURE IN — A LEVER A/B
CANNOT TELL "THIS TIER IS SLOWER" FROM "THIS TIER NEVER RAN" (#97
increment 0, 2026-09-02).** `MYLANG_JIT_OFF=norec` said the record-less
call tier COST 09_fib_recursive 4.75%, on the one bench the whole call
arc exists for. It was not the tier: 555,823 gates, ZERO pushes. The
gate `norec_had_cached` refuses a body containing `CachedCallV`, whose
hazard — a live vframe pure cache a record-less return cannot stash —
**can only exist when the pure-call cache is ON, and every measurement
here runs `-npc`.** So the number was an honest measurement of a tier
that never executed, and it sat in a plan for days directing the work.
One conjunct (`&& g_pure_cache_enabled`) is **-20.7% Ir** there.
**A gate must name the hazard's PRECONDITION, not just its SHAPE** —
`norec_had_cached` describes *this body contains a cached call*, which
was read as *a cache may be live*; the two differ by one runtime flag.
And when the fix makes a runtime flag a soundness precondition of
EMITTED CODE, state it as an `ML_CHECK` at the site that would violate
it (`Frame::ensure_pure_cache`), not as an audit — an audit is a
snapshot. Record: `docs/jit-optimizations.md`, *#97 increment 0*.

The RULES that came out of that work stay HERE, because a rule must be
obeyed before you know you are in the area it governs:

**⛔ THE AUDIT-TABLE STAGE TRAP (2026-08-04) - `visit_use_def` did not
know the B1/B2 SPECIALIZED family, and NOTHING could see it.** The
table (codegen.cpp) is consulted by the PEEPHOLE's E1 liveness and by
`compute_ref_slots`, and BOTH run before `specialize_arith_ops` - so
the 23 specialized opcodes (IntAddRR .. FloatMulRI) simply never
reached it and their absence was invisible. But **`jit_fwd_info` runs
at JIT TIME**, on the specialized code, and its contract for an
unaudited op is the conservative BARRIER `lin = all` - every temp live
at every pc. So both of its consumers were silently inert: lever A's
`skip_write` (whose own note already suspected it) and C4a-i's
read-elision entry gate, which refused every float temp and made the
whole increment measure FLAT. C4a-i had a second, smaller bug of the
same family - it tested `fwd_lout` (live-OUT) where it meant live-IN,
so a run head whose first op writes the temp trivially "read" it as
live; `jit_fwd_info` now exports the fixpoint's own `livein` beside
`liveout`. FIXED: the family joined the table. Measured (Ir/scale,
OPT=1 ASSERTS=0): **55_float_sum -15.0%**, 40_math_builtins -3.2%;
54/04 byte-flat (C2a already pinned their float locals), every int
bench byte-flat (`skip_write` stays blocked there by ref_slots'
conservatism - lever A's documented throttle). PINNED by
`jit_fread_temps_audited` over a compile-time `g_jit_fread_temps`
count of admitted TEMPS: `g_jit_fread` cannot see this - it bumps per
fragment ENTRY, which the two LOCALS alone satisfy - and removing the
family from the table again fails the test (watched).
**IT RECURRED ON THE SIBLING TABLE (2026-08-05), and that is the
strongest possible argument for the rule below.** `op_writes_scalar`
lives in the SAME file, is consulted by `compute_ref_slots` at the SAME
pre-specialization stage, and was NOT fixed when `visit_use_def` was -
because at that stage it cannot see the family either, so its absence
was equally invisible. **C5** is the first consumer to ask it at JIT
time, on the specialized code, and its conservative "not a scalar
write" answer silently refused most real arithmetic: 64_struct_create
kept every store guard it was supposed to lose. Adding the 23 opcodes
changed NOTHING for `compute_ref_slots` (they do not exist at its
stage - `-vd` dumps are byte-identical) and read **-32.0% on
54_mandelbrot, -28.1% on 03_int_arith, -24.1% on 64_struct_create,
-16.7% on 06_if_branch, -15.4% on 07_nested_loops, -14.8% on
04_float_arith**, -7.1% / -5.8% / -1.2% on 55/46/40, everything else
byte-flat. The net is a `jit_release_c5` case whose qualifying temps
are written ONLY by the specialized family, so the table losing them
again fails a test instead of costing 20% in silence.
**⛔ AND THE SAME TRAP HAS A SECOND SHAPE: A WRITE THAT IS NO LONGER
AN OPCODE (2026-08-13).** `compute_ref_slots` derives a chunk's
`ref_slots` from instruction write-dsts via `visit_use_def` - complete
only while every write to a frame slot IS an instruction. **#78 step D
broke that premise**: deleting the interpreted `CatchTest` chain moved
the catch binding into the RAISE PATH, where `vm_dispatch_exc_body`
does `ctx.frame->at(cl.bind_slot).put(...)`. No opcode writes that
slot, so it never entered `ref_slots` - and `catch (T as e)` binds a
STRUCT INSTANCE, a reference. `pop_window`'s release scan skipped it
and the hardened re-scan aborted (`rec.window[i]...->t < Type::t_str`)
on any frame catching a CALLEE's throw with a bind. The same-frame and
top-level spellings release elsewhere and were fine, which is why no
corpus program in the project's history had tripped it. Both `-rt` and
`corpus_diff` stayed GREEN with the fix removed; the Net 3 enumeration
failed 16 of 96 at depth 2. Fixed by feeding `handler_sites`' bind
slots into `compute_ref_slots`; pinned by
`tests/functional/11_catch_bind_release.my`.
**When a RUNTIME path starts writing a frame slot, it must join
`ref_slots` - an opcode-derived table cannot see it.**

**⛔ AND AN EIGHTH SHAPE, ONE LEVEL IN: A TABLE'S INPUTS MUST BE
COMPLETE BEFORE ANY RULE IN IT BECOMES RELATIONAL (#97 step 5,
2026-08-27).** `compute_ref_slots` marks a slot that may hold a
reference, and `compile_func_body` unioned the non-scalar PARAMETER
slots into the result AFTERWARDS - the bind writes them and no
instruction does, so `visit_use_def` cannot see them. That order was
safe for years because every marking was INDEPENDENT: a late union of
extra members changes nothing about the members already decided.

It stopped being safe the instant one rule READ another entry to decide
its own. Teaching the table that a `MoveV`'s dst is a reference only if
its SOURCE is - the fix for "every argument temp in every program is
reference-carrying" - made `move t = param` ask about a source the pass
believed trivial, because the params had not gone in yet. The seeds are
an INPUT now (`codegen_chunk`'s `ref_seeds`), not a post-hoc union.
`jit_ret_audit` caught it on the first run and the old order is watched
failing (rc 134).

**When you add a rule that derives one entry from another, re-ask where
every entry comes from** - including the ones no instruction writes.

**THE RULE this earns:** a table is "audited" only for the PIPELINE
STAGES that existed when it was written. A pass added later, at a
DIFFERENT stage, sees a different opcode universe - and a conservative
fallback means the gap costs silence, not failure. When you add a
consumer of an audited enumeration, ASSERT THE TABLE COVERS ITS INPUT
(the way `visit_pc_fields`' remap net and the `ref_slots` audit do),
or the next such gap will also be found only by someone reading a
disassembly for an unrelated reason.
**⛔ AND A THIRD SHAPE: THE TABLE STAYED PUT WHILE AN OP CHANGED
UNDER IT (2026-08-13).** `op_writes_pure_target` (codegen.cpp) lists
the ops whose `.target` may be RETARGETED, so `<produce t>; MoveV
rArg = t` fuses into `<produce rArg>` for a call argument. Its
soundness needs the op to be the SOLE producer of that temp, and its
own comment has excluded `MoveV` since 2026-07-26 for exactly the
JOIN shape that breaks it. **`LogV` was in the list and belonged
there** - a `&&`/`||` chain was a straight run of LogV ops, one
producer each - until **#138 gave the chain real short-circuit
branches**. `emit_logical_chain` then wrote ONE dst from N arms: a
join whose tail is a LogV, not a MoveV. Retargeting only the last arm
left the short-circuiting path writing the old temp, so
`var dyn s = runtime(3); print(s > 5 && s < 6);` printed **`3`**
under the VM and `false` in the tree-walker - a wrong answer and a
RULE 2 divergence, latent in 8 corpus programs (bytecode changed,
output did not). **When you change HOW a construct lowers, re-audit
every table that classifies its OPCODE** - the entry does not have to
be edited to become false.
**IT HAPPENED A THIRD TIME, AND THE FIX STOPPED ASKING THE TABLE
(2026-09-25).** The TYPED ternary ends its else arm on a `LoadImm`,
which is whitelisted, so `g(1, i == 2 ? int(runtime(-5)) : 1)` staged
the literal on both paths - a wrong answer in the DEFAULT engine
whenever the callee is not inlined. A join is a CONTROL-FLOW fact, not
an opcode one, so `compile_to_run_slot` now declines the retarget when
any branch in the element's code lands past its last op
(`visit_pc_fields`); the whitelist only says which producers CAN be
retargeted, never whether this one is the sole producer.
**⛔ AND A FOURTH SHAPE, THE CHEAPEST TO PREVENT: THE OPTIMIZATION
WHITELIST NOBODY RE-READ (2026-08-16).** `jit_fwd_producer` /
`jit_fwd_consumer` (jit.cpp) list the ops lever A may forward a value
between. They were written over the B1/B2 specialized family as it
stood - Add/Sub/Mul/And/Or/Xor, RR and RI - and `specialize_arith_ops`
LATER grew **IntShlRR/RI, IntShrRR/RI** and IntModRI. Nothing
re-audited the lists, and nothing could notice: an unlisted op simply
does not forward, so `t = a >> 3; a = a ^ t` - a temp alive for ONE
instruction - kept paying a type store, a payload store and a reload,
per shift, per iteration. Admitting the shifts read **-21.0% Ir on
83_regs_int_40 and -17.97% on 80_regs_int_08**, 11 corpus programs
changed and every other one byte-identical.
**The generalisation: a table whose stale entry costs an OPTIMIZATION
is not self-announcing the way one whose stale entry costs
CORRECTNESS is** - `verify_chunk` fails the BUILD, this failed
nothing. FOUR nets ran over it and every one was structurally
incapable of seeing it, which is the part worth internalising:
 - the 5-mode differential, `corpus_diff` and all four fuzzers are
   blind BY CONSTRUCTION - forwarding changes no observable behaviour,
   so the answer is right whether the value travelled in RAX or
   through a slot. **An optimization that only affects SPEED has no
   correctness oracle**, the same structural gap as *Testing an AST
   TRANSFORM*;
 - `jit_counter_coverage` asks "did this lever run AT ALL?" and
   `g_jit_fwd` was non-zero throughout - the add/mul shapes fire. A
   whole-lever counter cannot see "runs for 12 of 17 opcodes";
 - the lever's OWN test, `jit_fwd_deadtemp`, had its cases written
   FROM the whitelist, so it exercised exactly the opcodes already in
   it. **A test derived from a table can never find a hole in that
   table** - this is the deepest of the four and the one to watch for
   everywhere;
 - no corpus program had a dense shift loop until #96 wrote one.

**⛔ AND IT HAPPENED AGAIN IN THE OTHER DIRECTION (#113,
2026-08-27) - THE OPS THAT WERE NEVER CONSIDERED.** The shifts were
a table gone STALE. `LoadCaptureV` / `StoreCaptureV` had never been
in these lists at all, so a closure's captured counter moved
through memory twice for one `add`: the read stored payload AND
type into a temp the next instruction reloaded, and the write
reloaded both out of the slot the instruction before had filled.
Admitting them read **-4.55% Ir on 11_closure_counter** and took
its closure fragment from 53 to 44 instructions per call. The
ratchet cannot catch this one - it walks the specialized-arith
RANGE, and these are not in it - so the lesson is the older one:
when you build a lever, enumerate what it could serve, not only
what it serves.

**⛔ AND A TENTH SHAPE, FOUND BY BUILDING A NEW CONSUMER (#106 phase 2,
2026-08-29): `OpCode::Throw` IS NOT IN `visit_use_def` AT ALL.** It
reads `a_slot` and writes no frame slot, so it belongs in the verified
set; being absent makes it a BARRIER, i.e. "reads every temp and may
write anything". `compute_nonneg_slots` (the new consumer) fails closed
on a barrier, so **42_exceptions - whose
`for (var i = 0; i < N; i++) { ... i % 2 ... }` is the qualifying shape
exactly - declines the whole chunk** and keeps a six-instruction sign
bias it does not need. The same absence costs lever A and the E1
liveness inside EVERY try body, and nothing announces it: a barrier is
conservative, so the answer stays right and only the speed moves.

**FIXED the same day, and the ledger says where the cost actually was:**
42_exceptions took the arm it had been declining (200,000 of 200,000
pow2 reductions, from 0) for **-0.26% Ir** - while **69_exc_crossframe
read -6.03%** with no div or mod in it at all. That second number IS the
liveness half, and it is 20x the first: the barrier was costing lever A
and E1 inside the try body, exactly as predicted and nowhere near where
the search started. 70_exc_runtime_error, 71_exc_no_throw,
72_exc_finally, 03_int_arith and 01_while_loop are flat to the
instruction.

**The generalisable half: a table's gaps are found by writing a new
consumer of it, because the new consumer is the first thing that cannot
afford them** - and the gap's real cost is rarely paid where the new
consumer noticed it.

**IT HAPPENED A SECOND TIME, SIX OPCODES AT ONCE, AND THE SAME WAY
(#25, 2026-09-21): THE ELEMENT-STORE FAMILY WAS NOT IN
`visit_use_def` EITHER.** `StoreElemInt/Float/Value`, `DictStore`,
`StoreMemberV`, `StoreElem2V` - every one a barrier. Found by W3, the
newest consumer, because `compute_ref_slots` BAILS on a barrier and so
listed EVERY slot of any function containing `a[i] = v` as
reference-carrying (76's `refs=[0 1 2 3]` for an array, an int and two
temps). And again the cost was not where the finder looked: 76 read
-9.0% Ir, but **60_bit_sieve -23%, 14_array_subscript -20%,
86_elem_arith_compound -20%, 68_nested -18%** - the E1 peephole
retargeting and fusing past the store, and the C5-class write guards
and arm scans on temps that were never references. The rows say what
the VM reads: base (when its KIND is local), keys, value - and NO def,
because the COW paths rewrite the container handle in place, type
unchanged, and a def would only kill C4d's `(slot, def)` fact for
nothing. The two CHAIN forms stay barriers on purpose: their keys live
in a pool the Instr-only signature cannot reach. **Pinned by
`use_def_store_family`, which was the ONLY net that fired on any of
three sabotaged rows** - the five-mode differential and corpus_diff
stayed green through a dropped value use, an invented def and a global
index reported as a frame slot. A wrong row in this table is not an
answer the engines can disagree about.
**AND A POOL-KEYED RUN CAN JOIN THE TABLE (2026-10-03):**
`visit_use_def_pooled(in, u, d, chunk)` is the table's pool-aware twin:
an op whose operand run lives in a pool (the in-place builtin calls:
CallBuiltinLV, LVElem, LVMember) gets its row only there, and stays a
barrier in `visit_use_def` proper (a separate function, so the row's
branches are not instantiated once per caller - they cost 14 coverage
elements that way). Pinned the same way,
by `use_def_builtin_lv`. **A consumer that can hand it the chunk must
ask it, not the table:** `compute_ref_slots` asked `visit_use_def`
proper until 2026-11-09 and so listed EVERY slot of any function
calling pop / sort / insert (`ref_slots_builtin_lv` pins the lists).

**THE FIX, AND THE PATTERN TO REUSE: derive the test from the OPCODE
ENUM, not from the table.** The B1/B2 specialized family is a
CONTIGUOUS range (`IntAddRR .. FloatMulRI`, bytecode.h), so
`jit_fwd_family_coverage` (tests.cpp) walks the range and requires
every member to be CLASSIFIED - forwardable, or exempt with a written
reason - and requires each row's claim to MATCH the live predicate in
both directions. Adding an opcode to that range without deciding now
fails with the opcode NAMED. Watched failing three ways: the shifts
dropped from both whitelists (8 lines, one per opcode per side), a row
deleted ("opcode #104 (IntShlRR) joined the specialized family with no
row here"), and a row claiming an exemption for an opcode that is
whitelisted.
For that to be possible the whitelists had to be answerable at the
OPCODE level (`jit_fwd_op_is_producer` / `jit_fwd_op_consumer_slots` /
the float twins, jit.h) - and the Instr-taking predicates are now
BUILT on those, so this is one edit site, not a second copy free to
drift. Verified as a pure restructuring: emitted code byte-identical
on all 94 corpus programs.
**Do this for the next opcode family that gates an optimization.**
And when you add a lever, give it a JITSTATS row too - `g_jit_fwd` was
bumped from emitted code and appeared in no REPORT table, the third
counter found that way.
**DONE WHOLESALE (#98, 2026-08-25): `opcode_table_census` (tests.cpp)
is that ratchet over the ENTIRE opcode enum x SIX opcode-keyed
optimization tables** - `jit_op_eligible`, `op_fully_native`,
`pick_visit_op` (register caching / LSRA qualification),
`op_is_simple_island`, `op_writes_pure_target` (the arg-staging
retarget whitelist) and `bc_inline_op_ok` (the splice whitelist) -
one row per opcode, each claim checked against the LIVE predicate
through exported forwarder shims (jit_test_* / bc_test_*), in both
directions. **Adding an opcode now fails this test until all six
columns are decided**; a deliberate non-answer is a row note, not a
silent `default`. Its first run found and fixed two real holes: the
CallBuiltinLV family was unlisted in `pick_visit_op` (one sort/pop in
a run turned register caching off for the WHOLE run), and both struct
ctors were left out of the #56 deletability batch though convey-only
(the boxed one also missing its emit exc-stamp and the `catch (...)`
eptr net - a #142-class terminate hazard). Record:
docs/jit-optimizations.md, the #98 entry.

**⛔ A SEVENTH AUDIT-TABLE SHAPE: A PROPERTY WRITTEN BY THE PASS YOU
ARE INSIDE (#97 step 4, 2026-08-27).** The first six are about a table
that went stale. This one is about a FIELD that is not written YET.
`Chunk::sync_entry_off` and `Chunk::norec_ok` are both set at the END
of `jit_compile_chunk` for that chunk, so a caller emitting a call to
it reads them correctly - unless the callee IS the chunk being
compiled. A SELF-RECURSIVE call (fib -> fib) therefore sees
`sync_entry_off` unset, and `norec_ok` unset reads as **false**, which
is a legal value meaning "no record-less tier". Gating on them took
09_fib_recursive's baked reach to **4 of 555,823 calls** and would have
silently disabled the no-record tier at the one site that needs it.

**AND THE FIX IS NOT "READ IT IF IT HAPPENS TO BE SET".** That makes
the EMITTED CODE DEPEND ON COMPILATION ORDER, and the JIT's Pass B
walks a POINTER-keyed map - so `-vdj` would stop being reproducible,
which is precisely what `scripts/vdjcmp` is. The elision is allowed
for exactly ONE caller, on a structural argument rather than on luck:
**MAIN is compiled LAST**, after every function body, so every callee
it can name is already placed (`bake_final`; a null
`g_cur_caller_desc` IS main). **#97 F1 added the second such
argument, and it is the same kind:** Pass B jits every frameless
LEAF body FIRST (a stable partition in `vm_jit_program` - a leaf
names no callee, so it needs no placement of its own), so ANY caller
may read a leaf callee's placement. A CALLING callee has no such
order (mutual recursion is a cycle), so #97 G1 does not read its
placement at emit time at all: the site loads the callee's
`Chunk::frameless_entry_abs` at RUN time and declines when it is
null. **When you read a field at emit time,
ask which PASS writes it and whether that pass has run for THIS
object** - and if the answer varies, do not let it vary per run.

**⛔ A HELPER'S REGISTER ABI IS THE EMITTER'S JOB, NOT THE CALLER'S
(2026-08-05).** THREE bugs in two days were one shape - an implicit
register contract violated by a caller: C4a-ii forwarded a value in
xmm0 across a store whose cold arm calls jit_put_float, which clobbers
xmm0; C4b inc 2 let the result live in xmm1 and handed THAT to the same
helper (bench/my/55 off by 1.5); and store_dst's cold arm clobbered RAX,
which ForLoopStep reads immediately after for its loop test (an
OutOfBounds). Detectors kept finding them one at a time, so the
contracts moved INTO the emitter: `emit_put_scalar_call` takes the
VALUE REGISTER and materialises xmm0 itself, and store_dst's cold arm
restores RAX unconditionally - its `keep_rax` parameter is DELETED
rather than defaulted, so no caller can believe it still decides
anything. A caller can still pass the wrong value; it can no longer
forget an ABI. Measured byte-flat (55/46/01 per scale) - the cold arm
already paid the move, and the hot two-store path preserves RAX free.
**When you add a helper the emitter calls, make its argument registers
PARAMETERS and say what it clobbers.**
**And the CALLEE's side is declared by its SIGNATURE (2026-10-02):**
`call_direct` / `call_direct_framefree` / `call_rax` take a `Helper`
built from the helper's TYPED function pointer, which derives the SysV
argument registers it reads (GP and xmm, by position); REGTRACK's
`trk_call_args` requires each to be written by the op emitting the call.
Pass the helper, never `reinterpret_cast<const void *>(helper)`; an
untyped pointer states its ABI (`Helper::untyped`, `Helper::fragment`).

**⛔ A FIFTH AUDIT-TABLE SHAPE: AN `&&` OVER A FAMILY IS A TABLE THAT
DOES NOT LOOK LIKE ONE (#96, 2026-08-16).** The four traps above are all
`switch` statements, so "go re-read the audited tables" never pointed at
this one. The JIT emitter holds THREE vectors describing what currently
lives in a register — `cache` (N5 int pins), `fcache` (C2a float pins)
and `tflush` (C3 type-elided slots) — and FOUR sites enumerated that
family by hand:

    flush_cache()   three loops, one per vector                    OK
    exit_pc()       cache.empty() && fcache.empty() && tflush.empty()  OK
    the brk guard   !cache.empty() || !fcache.empty() || !tflush...    OK
    the barrier's CLEAR   cache.clear(); fcache.clear();           ⛔ 2 of 3

C3 added `tflush` and updated the first three. The fourth — two
`.clear()` calls that were supposed to mean "empty EVERYTHING" — was
missed, so a barrier'd exit answered "something is still cached", took
the FLUSHING epilogue, and that epilogue writes the whole RESTORED cache:
pre-call register values over the slots the helper had just written,
which is the exact clobber the clear exists to prevent.

**⛔ AND WHEN THE FAMILY IS AN OPFLAGS BIT, ENFORCE IT IN THE ACCESSOR
(#120, 2026-08-29).** `Instr::opflags` is a `uint8_t` with all eight
bits spoken for, so a new per-instruction fact SHARES a bit with an
unrelated opcode family — `cap_scalar` shares 0x40 with
`elem_bool_hint`, and `ret_scalar` now shares 0x80 with
`struct_checked`. The safety argument is always "these two opcode
families do not overlap", which is a boolean over a family and so is a
table in different clothes; its failure mode here is a LEAKED
REFERENCE. State it as an `ML_CHECK` on the opcode INSIDE the accessor,
not as a comment above it — then asking the wrong family aborts by name
instead of returning a plausible answer.

**⛔ AN ELEVENTH SHAPE, AND IT IS THE COST OF DELETING A PARTITION
(#123, 2026-08-29): ONE BIT ANSWERING TWO QUESTIONS.**
`RegAlloc::busy` means "taken right now". Under the allocator's
TRANSITION mode that is a **PER-PC** fact - the binding gives a
register back the moment its abstract register has no ENTRY occupant,
because each install re-takes it at its own pc. A **RUN-SCOPED**
consumer - the float literal pool, the #112 capture base - asks the
same bit and reads the give-back as "free for the whole fragment".

Both then own the register. The literal's per-entry reload is emitted
after the cache loads, so it wins, and the pinned local falls back to
memory with a type dispatch four times an iteration: **+45% Ir on
05_mixed_arith, 4.54x on the wall clock**, with `-rt` 1978/1978,
corpus_diff 34/34 and every fuzzer green. The ANSWERS were right; only
the speed collapsed, so no correctness oracle could see it.

**The half worth carrying: the code was immune BEFORE only by
ACCIDENT.** `FLIT_REGS = {2,3}` and `FCACHE_REGS = {4,5,6,7}` were
disjoint by construction, so those two consumers could not collide
however confused the bookkeeping was. **Deleting a hand-partition
converts every latent bookkeeping error in that resource into a live
one - and they do not all surface as wrong answers.** Expect the
second one after you fix the first: #123 hit this class twice, once on
the TAKE path (a wrong answer, found in minutes) and once on the
GIVE-BACK path (a silent 45%, found only by the benchmark).

Fixed by giving the two questions two bits (`planned`/`fplanned`);
found by logging every take/give inside the allocator, which showed it
in five lines. **When a resource has two lifetimes, it needs two
bits** - and when you delete a partition, go looking for who was
relying on it.

**A boolean chain and a run of `.clear()` calls are the same enumeration
in different clothes.** When you add a member to a family, grep for every
site that mentions ALL the existing members together. FIXED
STRUCTURALLY: `snapshot_cache()` / `restore_cache()` /
`clear_cache_state()` / `cache_live()` are adjacent in `Emitter`, are the
only places the family is listed, and `clear_cache_state()` ML_CHECKs
itself against `cache_live()` — so dropping a vector from one and not the
other aborts BY NAME (watched: reintroducing exactly the original miss
fails `-rt` instantly).

**⛔ A SIXTH SHAPE, AND THE CHEAPEST TO WALK INTO: A WRAPPER WHOSE NAME
ENCODES ITS OPERAND IS INVISIBLE TO AN AUDIT THAT GREPS FOR THE OPERAND
(#96 step 3, 2026-08-17).** The JIT held the `t_int` / `t_float` Type
singletons in rsi/r8 and re-materialised them at every fragment entry
and after every helper call. Once the low-address arena made a tag an
`imm32`, those `movabs` became dead — *provided nothing reads the
registers*. The audit for readers was `grep -n "R8R\|RSI"` over the
relevant emitters, and it came back clean, twice. It was wrong, twice,
because the four readers are spelled

    e.cmp_rax_r8();   e.cmp_rax_rsi();   e.cmp_rdx_r8();   e.cmp_rdx_rsi();

— nine call sites, and **not one of them mentions the register as an
argument**. The register is in the METHOD NAME.

The two failures are worth separating, because the second is the nastier
diagnostic:
 - deleting the materialisation first cost four FLOAT tests, via
   `emit_float_load`'s type dispatch — a visible wrong answer;
 - after fixing those it cost the whole **#95 nested-store tier**, which
   **still emitted perfectly**. `-vdj` showed the inline fast path
   present and correct; at RUNTIME its value-type guard compared against
   a garbage register, so every store declined to the helper and the
   emitted-code counter read **0 of 64**. An emitted-code counter proves
   the code was EMITTED; when the thing that broke is a GUARD, reach is
   zero and the counter looks exactly like "the tier was never
   nativized".

Fixed structurally: `store_type_tag(disp, tag, fallback)` and
`cmp_reg_tag(reg, tag, fallback)` are the ONLY tag store / tag compare
entry points, both take the tag as an ARGUMENT, and the four fixed-pair
wrappers are DELETED so they cannot be reached again. **When you audit
for uses of a register, a value, or a slot, grep the ACCESSORS as well
as the operand — and prefer a seam that makes the operand an argument,
so the grep can work at all.**

**⛔ AN ORACLE THAT SHARES ITS SUBJECT IS NOT AN ORACLE (#96,
2026-08-16).** #96 widened lever A's temps-only liveness into an
all-slot one (`jit_slot_liveness`) by making BOTH wrappers over one
`jit_liveness_core` - correct, and it silently destroyed the natural
test. "The new analysis must agree with the old one on every temp"
reads like an independent computation of the same fact; after the
unification a bug in the core is on both sides and CANCELS. Watched:
making an unaudited op contribute NOTHING live - the direction whose
loss is a silent miscompile - left that comparison green. What catches
it is a check derived from the written CONTRACT ("an op
`visit_use_def` does not know leaves every covered slot live-in"),
plus a count that FAILS VACUOUS when no unaudited op appeared.
**The general rule: the refactor that unifies two implementations is
exactly the moment a cross-check between them stops being evidence -
re-derive at least one check from the SPEC.** Same family as "a test
derived from a table can never find a hole in that table".

**⛔ A POOL ORDERED BY PREFERENCE HIDES ITS OWN TAIL - AND THE SIXTH
SHAPE ATE THE TOOL BUILT TO PREVENT IT (#96, 2026-08-17).** r9 was added
to the JIT's caller-saved pin pool on 2026-08-16 and was a **shipping
wrong answer for a day**. The comment that added it claimed "r9 is used
in exactly TWO local scopes and both are already safe". False: r9 is raw
scratch in the CAPTURE ops and in every element tier
(`emit_elem_int_read`, `emit_store_elem_inline`,
`emit_load_elem2_inline`, `emit_store_elem2_inline`, `ForStepElemInt`) -
about 80 sites outside any `emit_call_prologue` bracket. Twelve lines
reproduce it: eight hot int accumulators in a closure loop plus
`s7 += cap` prints **56640** under `-tw`/`-nj` and **88854283473440**
under the JIT, because the entry emits `mov r9, s5` and
`emit_ctx_chain_r9` then walks the ctx through r9.

Three separate failures let that ship, and each earns a rule:

- **THE CENSUS WAS BLIND TO ITS OWN SUBJECT.** `scripts/regcensus.py`
  reported **14** sites for r9; the true figure is ~87. The misses are
  `movabs_r9`, `cmp_r9_rdx`, `lea_rdi`, `slots_to_arg0`,
  `store_elem_byte_dil` - the register is in the **METHOD NAME**, so a
  scan for the operand cannot see it. This is *exactly* the sixth
  audit-table shape recorded above, hit by the tool written to keep the
  arc honest. It now **DERIVES** the accessor set from the source (every
  `void name(` whose name, split on `_`, contains a register token) - so
  a new fixed-pair wrapper is counted the day it is written. **When an
  audit tool and your intuition disagree about a register, suspect the
  tool's blind spot before the intuition.**
- **THE POOL'S PREFERENCE ORDER IS A COVERAGE HOLE.** `take_reg` scans
  the pool in order, so the LAST member is handed out only to a run with
  the maximum pin count. r9 was 4th of 4, so `-rt`, all four
  differentials, `corpus_diff`, and every fuzzer exercised the first
  three heavily and r9 essentially never. A bigger corpus does not fix
  this - the allocator's own preference is what hides the tail.
  **`MYLANG_JIT_XROT=N` rotates the pool** so member N is handed out
  first; `corpus_diff --xrot` runs the matrix, and the
  `jit_xcache_pins` `-rt` case sweeps every rotation in-process. Making
  r9 FIRST fails `-rt` in seconds - which is how it was found.
  **Generalise: when a resource is allocated in a fixed preference
  order, the test net must permute that order.**
- **"SAFE BY THE SAME GATES AS X" IS NOT AN ARGUMENT.** r9 was admitted
  by analogy to r10/r11. A register joins only with its OWN sites
  enumerated against the gates. r8, audited that way, is genuinely safe
  (its raw-scratch use is confined to `emit_sync_push_native`,
  `emit_sync_call_inline` - both blocked by `jit_run_blocks_xcache` -
  and `emit_ret_native`, whose first act is `flush_cache()`); r9 is not.

**⛔ A FRAGMENT RETURN MUST NAME ITS WRITE-BACK CONTRACT (#96,
2026-08-16).** The N5/C2a register cache holds frame slots in registers
between an entry load and an exit flush, so a `ret` that leaves one
there resumes the interpreter on a STALE slot - a silent wrong answer.
`exit_pc` flushes automatically; **`frag_ret()` does not**, and 13 sites
call it directly. Seven of them were relying on an invariant written
nowhere near them: `pick_cached_slots` lists no call opcode, so it hits
`default: return {}` and a run containing a call is not cached. So
`frag_ret` now takes a `RetFlush` - `flushed` (a `flush_cache()` was
emitted on this path), `empty` (**ML_CHECKed**), or `epilogue`
(`emit_epilogues` only, where `exit_pc` already chose per exit). **A new
return site must pick one**, and `empty` is the one that will fail
loudly the day the allocator keeps a value in a register across a call.
Do not "fix" that abort by switching to `flushed` - emit the flush.
**That day was #97 increment 1b (2026-09-19):** the CALL family is a
CLASSIFIED op now, a call run pins, and the sync call's two SWITCH
exits emit the flush (`emit_divergent_flush`) before saying `flushed`.
Two rules it added: a multi-exit call emitter closes its bracket ONCE,
on the fall-through path - a divergent exit uses
`emit_call_epilogue_divergent`, and `op_boundary` asserts the count is
back to zero (it had been -4 per sync call, latent while no call run
could pin); and a gate that enumerates "is this slot register-resident"
must include the scan's TRANSITIONS, not only the entry occupants
(argfuse's `pinned()` did not, and fused a loop counter that lived in
r13). Record: `docs/jit-optimizations.md`, *#97 increment 1b*.

**⛔ THE 16-ALIGNMENT RULE IS "AT THE CALL", NOT "EVERYWHERE" - AND
THERE IS ONE CALL SEAM AND ONE rsp MODEL (SP1-SP3, 2026-09-22).**
System V requires `rsp % 16 == 0` AT the `call` instruction. This file
used to hold the far stronger *the body of every fragment is aligned at
ALL times*, propped up by `frag_entry`'s parity filler, a comment rule
that the hand-spill sites "push in PAIRS", and a third clause that had
been STALE for months - and checked by NOTHING. Four rules replace it,
and a new emitter must obey all four:

 - **EVERY emitted call goes through `Emitter::call_direct`,
   `call_reg` or `call_local_fixed_frame`** (#97 E2: a self site's call
   to its own fragment's frameless entry, patched once that entry is
   emitted) - all three open with `call_site()` and close with
   `call_done()`, and there is no fourth spelling. 97 sites used to
   open-code the reloc+E8 pair, so each carried the alignment
   obligation privately and "does this run emit a call?" had to be
   reconstructed from `call_relocs.size()`. The seam ALIGNS the call
   if the model says it must, so a site that spills an ODD number of
   registers no longer pads.
   **#97 E2e adds a second duty to the seam:** in a calling
   frameless body the vframe is published LAZILY, by `call_direct`
   (unless fixed-frame) and `call_rax` - so a C++ helper there must
   be reached through one of those two, never a bare `call_reg`,
   or it runs with a stale `ctx->frame` (a TESTS build's poison
   window then aborts it by name). **#97 R4 made a frameless LEAF
   lazy too, on a bet** that its normal-return path publishes
   nothing, so its site skips the restore. The one way to call C++
   there without publishing is `call_direct_framefree` /
   `call_rax_framefree`, for a helper that PROVABLY reads no running
   frame (a value's release, a lean closure constructor handed its
   slots, `jit_ret_norec` for a frameless frame, which finds the
   window from rbp). A helper wrongly called that way reads the
   poison window in a TESTS build; a publish the bet's count missed
   is caught at the site (`jit_vframe_published`). **Any other way control reaches
   C++ publishes too**: the exception epilogues and the ReturnV's
   BOUNDARY arm (a callback's owner reuses the frame for the next
   element - missing it was a release SEGV, 2026-09-25).
 - **EVERY emission that moves rsp goes through a seam that calls
   `Emitter::sp_move`** - push/pop, `push_base0`/`push_base`/
   `push_abs32`, `op_reg_imm` on RSP, `push_rbp`/`pop_rbp`,
   `frag_entry`'s pad and spill reserve, `frag_ret`'s `lea`, the
   native-stack switch. A missed one is not a wrong diagnostic, it is
   a SILENCED check: the model would say call-ready when it is not.
   `MYLANG_JIT_SPCHECK` (above) is the layer that catches that, and it
   is the reason that lever exists.
 - **⛔ A VALUE THAT DRIVES EMISSION IS NOT DIAGNOSTICS, WHATEVER IT
   LOOKS LIKE.** `sp_at_jump` only ever feeds an `ML_CHECK`, so it was
   written `#ifndef NDEBUG` - but it is ALSO how a label revives the
   model after a terminator. Compiled out, `sp_live` went false at a
   fragment's first `ret` and never came back, so every later call
   skipped BOTH the alignment and the check: bench/my/78 GP-faulted
   inside `jit_ret_norec` in an `OPT=1 ASSERTS=0` build while `-rt`
   2016/2016, every corpus matrix and even `--spcheck` on the DEBUG
   build were green. Same family as `trk_push`'s own ⛔.
 - **⛔ A SHAPE TEST ASSERTS ON AN INSTRUCTION, NOT ON THE TEXT THAT
   RENDERS IT (maintainer, 2026-09-22).** `decode_one` FILLS a
   `DecodedIns` - mnemonic plus typed `DecOp`s (`Gpr`, `Xmm`, `Cl`,
   `Mem{base,index,scale,disp}`, **`Slot`**, `Imm`, `Rel`, ...) - and
   `-vdj` is `render_op` of that, so a test reads the structure the
   dump was rendered FROM, through `g_jit_decode_sink`. The `native_*`
   string patterns remain for pinning a long SEQUENCE verbatim, which
   is what they are good at; they degenerate the moment a test wants to
   say something about ONE OPERAND.
   **⛔ AND DO NOT "FIX" THAT BY PARSING THE DUMP BACK** - that is a
   SECOND DECODER in all but name: it re-derives what the disassembler
   knew, it is not what `disasmcheck` cross-checks against objdump, and
   it cannot recover what the rendering COLLAPSED (the dump spells a
   scratch TEMP `rN`, the same as r8..r15, so `mov r10, rax` is
   ambiguous in the TEXT and not in the decode). ANCHOR the instruction
   under test - its destination store, its op mark - rather than
   counting matches. The decode FAILS CLOSED and has its own `-rt`
   self-test over every form the emitter produces. When you change the
   renderer or the decoder, `vdjcmp` byte-identity is the proof that it
   is inert.
 - **WHEN EVERY GUARD IS ELIDED, EMIT NEITHER THE JOIN JUMP NOR THE
   ARM.** A tier that falls to a helper behind one or more `ref_slots`
   guards has an UNREACHABLE helper when all of them are elided -
   nothing is patched to it - and the `jmp` that hops over it is ONE
   EXECUTED INSTRUCTION on the fast path. #113 gave the capture read
   this rule; `MoveV` did not get it for two more years, at about 40
   dead bytes plus that `jmp` per staging move (45_gcd **-2.93% Ir**
   when it landed). The rsp model is what found it - a call nothing
   branches to has no stack state to align against - and
   `g_jit_call_dead_model` is the ratchet, held at ZERO by *the CALL
   SEAM is total*.
 - **A CALL WHOSE CALLEE READS THE CALLER'S FRAME AT A FIXED OFFSET
   FROM THE RETURN ADDRESS uses `call_fixed_frame`.** The push
   protocol's captures (`[rbp+16]`), the pushed dst word (`[rbp+24]`)
   and the frameless WINDOW (`[rbp+32]`) are all counted through the
   residue the SITE pushed, so an alignment `sub rsp, 8` slipped in
   between the last push and the call MOVES the window. Found by
   sabotage, where it surfaced as a `jit_ret_audit` abort four layers
   from the cause.

Record, with the measurements and the seven watched sabotages:
`docs/jit-optimizations.md`, *SP1/SP2/SP3*.

**⛔ EVERY CALL TIER MUST END A RUNAWAY RECURSION IN `StackOverflowEx`
(2026-09-23).** Recursion depth is unspecified (RULE 2) - a tier may
carve windows from the native stack and go deeper than the slot
segment would - but it must still reach a CATCHABLE overflow, never a
SIGSEGV, and the rest of the output must not change. `driver_checks`'s
*overflow* case runs five recursion shapes at four caps under `-nj` and
five JIT configurations and compares everything but the depth. Its first
run found two real bugs in the depth-cap SWITCH materializer, reachable
only on a build whose native stack is off (a sanitized one, or
`MYLANG_NATIVE_STACK=0`). Record: *THE SWITCH MATERIALIZER* in
docs/jit-optimizations.md.

**⛔ AND IT BROKE AGAIN, ONE DAY AFTER THE ABS32 MEMORY OPERAND LANDED,
WITH THREE NETS PRESENT AND ALL THREE BLIND (2026-08-26 -> found
2026-08-27).** `mov rax, [+0x41250108]` - the arena global reached in
ONE instruction (#97 step 1a) - printed its RAW ADDRESS. Every other
baked pointer masks to `<addr>`/`<int-tag>`/`<helper>` for exactly one
reason, that two runs and two separately-linked binaries must produce
IDENTICAL text, and the new operand form was added without learning it.

**THIS IS THE MOST INSTRUCTIVE INSTRUMENT FAILURE IN THE REPO, because
the defences existed and each failed DIFFERENTLY:**

1. **`vdjcmp`'s SELF-TEST was correct and refused every comparison**
   from that commit on ("the same binary gave two different dumps for
   samples/gcd"). It was not lying - it was shouting. **Nobody ran it.**
   A self-test that fires only when someone remembers is not a net; it
   is now a CI step (`nets.yml`, the differential job).
2. **`-rt`'s ADDRESS-FREE INVARIANT check - written expressly to make
   this bug impossible - did not fire, because it ENUMERATED WHERE AN
   ADDRESS CAN APPEAR.** It walked `", "` operand separators and
   skipped anything whose first character was not a digit, on the
   reasoning that `[` begins "a register / [mem]". True when written,
   when an address could only be an IMMEDIATE; the new operand put one
   inside the brackets it was skipping. **⛔ THE NINTH AUDIT-TABLE
   SHAPE: a check that enumerates the PLACES a hazard can occur goes
   stale exactly like a table that enumerates the OPCODES that can
   cause it.** It enumerates nothing now - every number anywhere on the
   line, brackets included - with ONE exemption stated as a property
   (a control transfer's operand is a fragment-RELATIVE offset).
3. **Nothing checked the property END TO END.** `-rt` runs in-process,
   so it can only assert the invariant that IMPLIES reproducibility,
   never reproducibility itself. `tests/driver_checks` now spawns
   the binary twice and compares - the same split as every other
   driver-visible property.

**THREE RULES, all of them earned here:**

- **⛔ ADDING AN OPERAND FORM TO THE EMITTER IS A DISASSEMBLER CHANGE.**
  A new addressing mode, a new immediate position, a new prefix: the
  rendering obligation (mask every baked address) attaches to it, and
  no existing check can be assumed to cover a shape it was not written
  against. Run `scripts/vdjcmp BIN BIN` - not only after a change
  you believe is a pure restructuring.
- **⛔ A SELF-TEST THAT IS NOT IN CI IS NOT A NET.** The whole point of
  one is that it fires without being asked. If a tool can check itself,
  that check belongs in `nets.yml`.
- **⛔ WHEN AN INSTRUMENT REFUSES, THAT IS A RESULT.** "The tool errored
  so I moved on" is how a correct refusal becomes a silent regression.
  A refusal is a failing test.

(`MYLANG_VDJ_HEX=1` remains non-reproducible BY CONSTRUCTION - the raw
bytes contain the address - which is why the comparison path does not
use it, and why the driver check compares the plain dump.)

**⛔ `-vdj` IS REPRODUCIBLE - AND THE FOUR YEARS OF WORKAROUNDS THAT
SAY WHY YOU MUST FIX A TOOL, NOT ITS CALLERS (2026-08-17).** Comparing
two binaries' emitted code is a plain `cmp` now
(`scripts/vdjcmp OLD NEW`): baked addresses print as
`<int-tag>`/`<addr>`/`<helper>` - the operand SHAPE, which is all a
reader or a differ needs - with the digits behind `MYLANG_VDJ_ADDRS=1`.

This paragraph used to say the opposite ("comparing needs
normalisation") and prescribed a sed pipeline, ordered just so, because
a libm displacement is 5 or 6 hex digits depending on where the code
page lands. Every word was true and the whole approach was wrong:

 - **the masks rotted silently.** They were hex-only, and #96 step 3
   moved the Type singletons into a low-address arena so a tag encodes
   as an `imm32` - which the disassembler printed in DECIMAL. From that
   day `vdjcmp` reported **0 identical / 108 differing** for ANY
   pair of binaries. It was not an oracle; it was a constant
   "everything changed", and nobody noticed because that is also what a
   broken change looks like;
 - **no regex could ever have been enough.** A mis-decoded instruction
   emerges as bare `.byte 0xe0` / `nop` lines with no maskable token,
   and 31 of 108 programs differed from THEMSELVES that way;
 - **the disassembler was ALSO just wrong**, which the masking hid:
   5543 undecoded bytes corpus-wide, from six missing opcodes and a SIB
   decoder that never consumed its displacement (so `mov rdi, [rsp+8]`
   printed as `mov rdi, [rsp+rsp*8]` and desynchronised the fragment).

**THE RULE: fix the TOOL, not the script that reads it.** A workaround
in one consumer leaves the tool broken for every other consumer - and
for you, reading the dump by eye, which is the consumer that matters
most. `-vdj` now self-reports: a fragment it cannot fully decode prints
`⛔ DUMP IS UNRELIABLE: N undecoded byte(s), M skipped op mark(s)`,
and the `jit: -vdj decodes every emitted form, reproducibly` `-rt`
check fails the day a new emitted instruction form appears.

**⛔ BENCHMARKS ARE NOT FUNCTIONAL TESTS (maintainer-set, 2026-08-05).**
`bench/` measures THROUGHPUT - millions of iterations - and must NEVER
be used as a correctness corpus. A JIT bug shows on iteration 1 or not
at all, so running benches for it buys no coverage and costs minutes:
the first cold-arm stress lane took `-rt` from 2.6s to over TEN
MINUTES purely because the shapes it needed were buried in benchmark
loop counts. Functional tests live in **`tests/functional/`** - tiny,
self-asserting programs that CONSTRUCT the hazard shape on purpose
(a reference parked in the very temp a float chain reuses, a
ref-listed loop counter, each element tier and its decline) rather
than hoping a benchmark happens to contain it. `tests/corpus_diff`
runs those plus `samples/` in **0.2 seconds**, and its `--cold` matrix
in 0.7. Write a new dedicated test for the construct under test; do
not reach for a bench.

**⛔ EMITTER-ONLY CODE LIVES INSIDE `#if ML_JIT_SUPPORTED` (2026-08-05).**
The lever switches below first sat ABOVE the guard and broke three CI
lanes at once, none of them reproducible locally: macOS clang
`unused function 'jit_lever_forced' [-Werror]` (off-platform nothing
calls them) and MSVC `C4996` on their `getenv` (inside the guard it is
never compiled - which is why jit.cpp's OTHER getenv calls are fine).
The same push also hit `std::binary_search` in vm.cpp with no
`#include <algorithm>`: GCC and the local clang pulled it in
transitively, the runners' newer stdlib does not. **Before pushing a
JIT batch, compile the NON-JIT path**: temporarily flip jit.h's
`#if defined(__linux__) && defined(__x86_64__)` to `#if 0`, build with
BOTH g++ and clang++, run `-rt` (JIT mode self-skips; still
1715/1715), restore. And build once with **CMake** - that is what CI
runs, and `make` alone passed all three broken configurations.

**⛔ THE JIT'S TEST NETS - AND THE AXIS THEY ALL MISSED (2026-08-04).**
A JIT register bug needs THREE things to coincide: a PROGRAM SHAPE
(which temps are shared between reference-producing code and the hot
chain - slot allocation), a RUNTIME STATE (that slot actually holding a
reference when the guarded op runs, so the cold arm is taken), and an
EMITTER DECISION (which register the value is in - forwarding armed?
result in xmm0 or xmm1? pinned?). Measured against that: `-rt` varies
only the first, weakly (hand-written tests have few locals, so their
temps rarely collide); `tests/nested_fuzz` varies control flow but
is **INT-ONLY** by construction - it maintains a CPython twin, which
forbids int `/`, negative `%`, >64-bit ints and dict iteration - so it
can never build a reference/float temp collision; the 5-mode
differential is an excellent ORACLE over those same programs. Nothing
varied axes 2 or 3. That is why TWO bugs in one day were green
everywhere and both died instantly on a bench program (a real `main`
reuses its low temps for argv/print AND for the hot loop - exactly the
collision). Three nets now:
- **`tests/corpus_diff`** - tree-walker vs the default engine over
  `tests/functional/` + samples (14 programs, 0.2s). RUN IT with -rt,
  rel-hard, clang and the fuzzer on any JIT/register batch.
- **`MYLANG_JIT_COLD=tier[,...]`** - force a guarded tier's DECLINE arm
  so a path normally reached only by a runtime coincidence becomes the
  ONLY path (the RECYCLE=1 philosophy for the JIT). `refstore` forces
  the ref-listed scalar store's release-helper arm; `guard` (#97
  closure inlining) makes every GuardCalleeV MISS, running the inline
  cache's miss arm - the original call - which our own compilation
  never reaches (the analysis named the one callee), and which a wrong
  or tampered image would. `g_jit_cold_extra` (jit.h) is its
  in-process twin, OR'd in the way `g_jit_off_extra` is for the levers:
  a test that must run a cold arm sets and restores it. On its FIRST
  run `refstore` found a real latent bug in 0.7s: `store_dst`'s cold
  arm gated its RAX
  reload on `keep_rax`, but `ForLoopStep`/`IntAddStep` store the
  counter and then `cmp rax, <bound>` - so a ref-listed counter taking
  that arm compared garbage and the loop ran the wrong number of times.
  The reload is unconditional now (it costs the hot path nothing).
  Opt in PER CALL SITE via emit_ref_check's `cold` parameter - a
  first version overrode the shared helper for every caller at once,
  which is the wrong granularity for a knob meant to isolate one tier.
- **⛔ LEVER A FORWARDS LOCALS TOO, AND THE TEMP RULE MOVED (#96,
  2026-08-16).** Lever A's arming test used to require a TEMP
  destination. That restriction belongs to the WRITE ELISION - only a
  temp's liveness proves the slot dead - not to the READ, and eliding
  just the read still removes a real instruction: on a memory-backed
  local it is a store-to-load-forwarding stall ON the dependency chain
  (`mov a4, rax; mov rax, a4; sar rax, 7`). The test now sits inside
  `skip_write`, which is ALSO where `tb = fdst - slot_count` stops
  being negative - **`1 << tb` for a local is UB**, and that is the
  trap in doing this the quick way. Measured -8.86% Ir / 0.89x on
  83_regs_int_40, 28 corpus programs changed, none regressed.
- **THE LEVER SWITCHES** (`MYLANG_JIT_OFF=lever[,...]`, jit.cpp): the
  JIT analogue of `--no-opt`, which CLAUDE.md already mandates for AST
  transforms for the same reason (`-nj` is all-or-nothing and localises
  nothing). Levers: cache, fcache, telide, fread, flit, fwd, ffwd,
  resreg, hoist, hoist2, mfact, cest, relent, norec (the no-record
  call tier, DEFAULT ON since 2026-08-12 - its TESTS nets self-adjust
  per mode, so `-rt` is green with it on OR off), argfuse (#162: a
  reference argument already in a named local is bound STRAIGHT from
  that slot and its staging MoveV is not emitted; the cold arms
  materialise the run. A FRAMELESS site - #97 inc 3 W2 - fuses ANY
  named local, pinned or not: the site builds the callee's window
  itself and binds each argument from where it lives at that pc, a
  pin from its register; its decline trampoline materialises the
  run the same way; a TWO-WAY value site - E3 - dispatches on the
  live descriptor into one of two such tails; W3: the site leaves a
  window slot UNINITIALISED when it is not a parameter, not
  ref-listed and written ONLY by ops in `jit_instr_stores_dst_raw` -
  a per-INSTRUCTION whitelist an op joins only when EVERY tier of its
  emission stores the dst raw; a TESTS build poisons such a slot with
  `jit_poison_type`, so a wrong row aborts by name. Without TESTS the
  slot is raw stack, so a whole-window scan must skip it UNREAD:
  `jit_ret_audit` (VM_HARDENING) read one and SEGFAULTED on a debug
  build with no test suite until 2026-10-11 - the `dbg-nt` lane, in
  CI now, is the configuration that sees it. ⛔ AND "written
  only by raw ops" is VACUOUSLY true of a slot NO op writes
  (2026-09-22, myv_fuzz small-60 on a v18 image): a mutated ctor dst
  left `p` unwritten, the site left it uninitialised, `p.x` read stale
  stack whose type word said "dict" - a SEGV in both builds. The site
  now also subtracts `Chunk::frameless_read_first` (a definitely-
  written dataflow over the CFG, `chunk_read_before_write`) from the
  LOCAL half; a parameter's bit is ignored - the fill writes it.
  `jit_chunk_frameless_derive` is the ONE derivation point for the
  three frameless facts (codegen, the splice, the loader). Emitted code
  byte-identical corpus-wide. ⛔ A RESET of a possibly-raw slot covers
  exactly that set (`frameless_init_free & ~frameless_read_first`): the
  boundary decline's dst reset (E2b) wrote `none` over EVERY dst and
  dropped a reference an initialised one held (a leak past the depth
  cap, 2026-11-09); W5: a frameless
  site BORROWS a non-escaping reference INLINE - the callee is baked,
  so `noescape_params` is an emit-time bit - as a raw copy with the
  `borrowed` byte set, declining ONLY an array whose slice byte is set
  to the helper (#94's slice rule); the arm tests that byte before
  calling the release helper; a proven-scalar parameter's tail stores
  are gone. The bit rides in the image since myv v17), capprot (W4: a
  W4 callee's frameless site leaves `ctx.captures` ALONE - the entry
  takes the capture base from the FuncObject in rdx - which is sound
  only while NO op in the body can reach `ctx->captures`: the
  `jit_op_w4_safe` whitelist, the post-emission check over the
  emitted call targets against `jit_w4_unsafe_helpers`, and a TESTS
  build's `jit_poison_captures()` installed as ctx.captures. A helper
  that starts reading `ctx->captures` joins that list - the poison is
  what tells you it did not. The TESTS arm restores the caller's
  captures UNCONDITIONALLY, which the release arm does not - so it
  first CHECKS the poison is still there (`jit_w4_captures_replaced`):
  a site that wrote anything else (the G2 empty set did, a release
  SEGV, #97 R3) was invisible to every TESTS lane until it did), xcache
  (#96: the
  CALLER-saved half of the
  pin pool - it holds hot locals too, spilled/reloaded around every
  helper call by emit_call_prologue/epilogue. **Which members a run
  may spend is a per-register CLOBBER MASK, `jit_xcache_clobber` -
  not a boolean.**
  It was a boolean until 2026-08-18, and the boolean cost a register
  for nothing: one C1 hoist region denied the WHOLE pool, though the
  hoist claims only r10/r11, and an element read on a loop-invariant
  base is exactly what CREATES a region - so "walks an array in a
  loop" and "may pin a caller-saved register" were mutually exclusive,
  0 of 20 hoist runs corpus-wide having a register left. Each
  contributor now names its own: hoist -> {r10,r11}, a MyLang call ->
  the whole pool ONLY when the run lost #124(b)'s bet (below); a type
  singleton still in a register is a B1 GRANT
  claimed as ra.busy, not a clobber entry - Emitter::grant_tag_regs
  decides it once per run and tag_holder() is the one query.
  **⛔ A DENY IS ABOUT SPENDING, NOT OCCUPANCY (#97, 2026-08-26):**
  it says this fragment may not HOLD a value there across a helper
  call, which is what a PIN does - it does NOT say the register is
  in use. So `alloc_scratch(..., transient=true)` ignores `denied`
  for a grant that lives and dies inside ONE op (acc_take, which
  always ignored it, is the precedent), while `busy` - a hoist
  region's claim, a tag grant - still excludes. Getting that
  backwards is not a wrong answer, it is a SILENT STARVATION: a run
  containing a MyLang call denied the whole pool, so every inline
  tier asking for scratch in exactly the shape it exists for
  declined to its helper and the counter read zero), xcall (#124(b):
  a run that CALLS may pin caller-saved too. Each MyLang call op is
  emitted with every caller-saved GP pin LIVE across it written back
  (payload and tag) and out of the register view - the call emitters
  use rax/rcx/r9/r10/r11 raw between their prologue and the `call`,
  so they must meet no such pin - and reloaded where the op's paths
  rejoin; a pin DEAD across it is dropped and re-adopted with no
  reload. ⛔ "Live" includes the call's FUSED argument sources: the
  dropped staging move is where the liveness credits the read, but
  the call binds at its own pc (missing it printed 771 for 3055). Pins
  live across a call are assigned callee-saved first. A run whose call
  INSIDE A LOOP had to write back a live caller-saved pin LOSES the
  bet and is emitted again with the old whole-pool denial - writing
  back per iteration measured +17% Ir on 97_regs_int_call;
  `MYLANG_JIT_FORCE=xcall` skips the bet (the soundness half alone).
  Float pins are untouched: xmm is all caller-saved and they were
  always spilled as payloads by the call bracket), tregs (#86: an
  expression TEMP may hold a register - the linear scan's second plan,
  run only when the locals' plan leaves three registers idle, at a
  budget two below the pool so the emitters keep scratch. A temp is
  admitted only if non-ref-listed, touched only by the specialized int
  family (IntAddRR .. IntModRI), not read by a ReturnV, not spanning a
  MyLang call, and never in rax/rcx/rdx (ISA roles) or a callee-saved
  register (a push/pop per entry); installed at its definition with no
  load, and a dead temp's evict writes nothing, in main too),
  bakecallee (#97 step 4: a call to a WRITE-ONCE global slot has a
  callee the emitter can NAME - `jit_baked_callee` reads it out of
  `JitCtx::slot_desc`, the same map `callv_native_ok` has always
  used - so the five descriptor gates, the window SIZE, the
  record-less fork and each proven-scalar argument's reference test
  become COMPILE-TIME constants and one identity compare is what
  survives. **Its FORCE half is not decoration**: the write-once
  gate is about PROFITABILITY (a reassigned slot fails the compare
  on every call and loses the cache that would have hit), so the
  compare is unreachable under our own compilation and deleting it
  leaves every net green - `MYLANG_JIT_FORCE=bakecallee` lifts the
  cost gate alone and makes it fail in `Frame::at`),
  lsra (#103 A': selects the LEGACY pick over the linear scan -
  a different PIN SET for the same program.  It was ONLY the
  `MYLANG_JIT_LSRA=0` env var until 2026-08-31 and so was absent
  from this matrix, which meant a whole second allocator was
  exercised by four hand-written `-rt` cases and nothing else -
  the "configuration nobody runs" shape.  NOT VACUOUS: 21 of the
  35 corpus programs emit DIFFERENT machine code under the two,
  which is 21 programs' worth of alternative slot -> register
  assignment - the axis the r9 bug lived in.  ⛔ It cannot see a
  bug that keeps the ANSWERS right: #123's give-back regression
  was correct-but-45%-slower and only the benchmark caught it),
  capbase (#112: a run making TWO OR MORE inline capture accesses
  walks `ctx -> ctx->captures -> data()` ONCE, at the run head, into
  a CALLEE-saved register claimed from whatever the pins, the C2b
  pair and trans mode's abstract registers left (#123: it asks
  `ra.take(CAP_ALLOCATABLE|CAP_MEM_BASE|CAP_CALLEE_SAVED)` - both
  requirements STATED, where the callee-saved half used to be
  implicit in a list's contents). **It is a BASE register, not a
  value register, and that excludes r12**
  - `(r & 7) == 4` is the ModRM encoding meaning "a SIB byte
  follows", which `load_base` does not write; `base_needs_sib`'s
  ML_CHECK caught it on the first run, exactly as its own comment
  predicted it would the day a base came from an ALLOCATOR rather
  than a literal.
  ⛔ **W6 (2026-09-22): CALLEE-SAVED IS A CONDITION, NOT A PROPERTY
  OF THE JOB.** It is what SURVIVES A CALL, paid for with a push at
  `frag_entry` and a pop at every exit - and a FRAMELESS entry runs
  PER CALL. A run that makes no call has nothing to survive, so its
  base is claimed from the caller-saved half (a `prefer` mask, never
  a capability: "caller-saved" is the ABSENCE of one) and joins no
  save list. "Makes no call" is two halves: `jit_run_blocks_xcache`
  refuses a MyLang CALL op statically (its emitter uses r8/r10/r11
  raw, outside any bracket), and the HELPER half is bet
  optimistically and settled from `n_prologues` after the run, with
  one re-emission. The base then needs a LIVE RANGE - it ends at the
  run's terminal ReturnV, whose arm uses caller-saved registers as
  raw scratch - and `reg_holds_pin` reads it, so the establishing
  loads must declare themselves MACHINERY. **`--xrot` found that
  last part on its first run** (r11 at rotation 11; the default
  rotation picks r10 and never meets the arm)),
  vfquiet (#97 R4, the quiet vframe of a frameless leaf), gproof (#97
  G3: an inline-cache guard a local `make.closure` proves emits
  nothing - `jit_guard_facts`, recomputed over the bytecode being
  run, so sound on an image), ghoist (#97 G1: a loop whose inline-
  cache guards read a slot the loop never writes checks them once,
  before the loop - a C1 hoist region with no element base; every
  post-call resume stub inside it RE-CHECKS the guards and resumes in
  the cold copy on a miss, since a switched call can come back into
  the loop), regcall (REGCALL 1A: a frameless callee's int parameters
  arrive in rdi/rcx/r9/r10 and its entry moves each straight into the
  parameter's pin, or writes the slot when it is not pinned - one rule,
  `jit_regcall_arg_reg`, for the site and the entry; step 4 is its float
  twin, `jit_regcall_farg_reg`, in xmm2-xmm5 (a declared or proven
  `float` parameter also gains pin evidence from its BIND, so it can be
  float-pinned at all); 1B, the result in
  rdx/rcx for a callee whose every return is trivial, has no lever:
  `Chunk::frameless_ret_regs` is derived and the site and the arm both
  read it), pincs (REGCALL step 1: a FUNCTION BODY whose run brackets
  no call pins in the CALLER-saved half - a REGCALL parameter in its
  own argument register - since a callee-saved pin costs a push/pop
  per ENTRY, i.e. per call; settled from `n_prologues` after emission
  with one re-emission, the W6/SP3 bet shape), retwb (REGCALL step 2:
  a function body writes no register-resident value back into its
  dying window - at the return, and at a linear-scan evict of a slot
  `jit_slot_liveness` proves dead (no try region in the body); the
  skipped slots are `Chunk::ret_unflushed`, which the hardened
  `jit_ret_audit` skips, since a frameless window's never-written
  REGCALL parameter slot holds stale stack), `all`.
  `tests/corpus_diff BIN --levers`
  runs the whole matrix. NOTE a lever-off config FAILS `-rt` by
  design - the coverage tests assert their own lever ran - so the
  matrix runs against the CORPUS, not the suite.
- **⛔ `MYLANG_NO_LOWMEM=1` - REFUSE THE LOW-ADDRESS ARENA (2026-08-18).**
  The JIT names `t_int`/`t_float`/`t_bool` with a sign-extended `imm32`
  only while they live below 2^31 (`lowmem.h`); everywhere else -
  Darwin, Windows, a hardened kernel, an exhausted low 2GB, **a failed
  `MAP_32BIT` on an ordinary Linux box** - every tag store and tag
  compare falls back to a REGISTER form instead. That is materially
  different emitted code, it ships, and **no build and no CI lane could
  enter it**, because the arena is decided by an `mmap` at static init
  with no switch. This is the `LTO=0` shape exactly: a configuration
  only one platform can take is a configuration nobody tests.
  Its FIRST run found a shipped wrong answer. `store_dst_bool` wrote
  the `t_bool` tag as `store_type_tag(a.type, t_bool, RCX)` - and when
  #96 step 3 made tags immediates, the `movabs RCX, t_bool` that made
  that call TRUE was deleted as "an instruction saved". Nothing else
  ever loads RCX with a tag, so on the fallback path every bool store
  wrote whatever RCX happened to hold **as the slot's type pointer**:
  7 corpus programs crashed or answered wrongly, `-rt` was 1922/1922
  and plain `corpus_diff` 20/20 (both watched). The seam is split now -
  `store_type_tag(disp, tag, held_reg)` ML_CHECKs that the tag is one
  of the two something actually materialises, and
  `store_type_tag_via(disp, tag, scratch)` BUILDS the value for any
  other - so the next tag cannot repeat it.
  **The general rule: an optimization that makes a register
  UNNECESSARY must not leave an argument behind claiming it is still
  LOADED.** Delete the parameter or honour it.
  **NET: the `nolowmem` JOB** (`.github/workflows/nets.yml`) - `-rt`
  off-arena, `corpus_diff --nolowmem` and `driver_checks`, over
  TWO builds because they catch different things, MEASURED by
  reintroducing the defect: **debug+ASan/UBSan ABORTS (rc=134)** with a
  located report, **release `ASSERTS=OFF` SEGFAULTS (rc=139)** - the
  raw crash a user gets once the ML_CHECK net is compiled away, in the
  configuration a shipped program actually runs. Each of its tests
  opens with a VACUITY GUARD (`guard_nolowmem` in tests/run) asserting
  `mylang -v` reports `lowmem 1` by default and `lowmem 0` under the
  env, in both directions: a lane that cannot prove it is in the
  configuration it tests goes green doing nothing the day a default
  moves (the `lto0` lane's reason for asserting `lto 0` first).
- **`MYLANG_JIT_XROT=N` - ROTATE THE ALLOCATOR'S SCAN** so a different
  one of several EQUALLY-WEIGHTED registers is met first
  (`tests/corpus_diff BIN --xrot` runs the matrix; `g_jit_xrot` is
  settable in-process, and `jit_xcache_pins` sweeps every rotation).
  `RegAlloc::take` scans in PREFERENCE order, so its last candidate is
  reached only by a run with the maximum pin count - which is how an
  UNSAFE register (r9) sat in the pool for a day, exercised by no net
  in the project, as a wrong answer. Unlike a lever switch this is not
  an A/B: every rotation must produce the SAME output, so it is a pure
  differential axis.
  **#123 MOVED IT INTO `RegAlloc::take`/`ftake`** (it used to permute a
  caller-saved ARRAY, and with the arrays deleted there would be
  nothing left to rotate - the axis would have gone silently vacuous).
  It reaches the WHOLE GP file and the FLOAT file now, period 16;
  `mylang -v` reports it and `corpus_diff --xrot` derives the sweep
  from that line rather than hardcoding a count.
- **`MYLANG_JIT_OFF=lsra` - the D3 REGISTER-ALLOCATOR lever, ⛔ DEFAULT
  ON since 2026-08-26.** ⛔ **IT IS AN ORDINARY LEVER NOW (#103 A',
  2026-08-31), AND THAT WAS THE WHOLE POINT.** It used to be THREE
  spellings of one gate - the `MYLANG_JIT_LSRA` env var, the
  `g_jit_lsra` global the coverage tests set in-process, and the
  lever - and it was in NO differential matrix, so a whole second
  allocator was exercised by four hand-written `-rt` cases and
  nothing else. The env var and the global are DELETED; the in-process
  need is `g_jit_off_extra`, the seam every other lever's test uses;
  and `corpus_diff --levers` (hence CI) now covers it. ON means the
  linear scan (`jit_lsra_assign` + snap/transitions + the float twin)
  chooses the register plan; OFF restores the legacy pick end to
  end, so a suspected allocator bug has a same-binary A/B one lever
  away. Flipped on the completed two-axis ledger: Ir zero
  per-iteration regressions corpus-wide (wins to -16.8%), wall
  geomean 0.997x over 87 (wins to 0.73x). The opt-out config stays
  covered: `corpus_diff --levers` runs the whole corpus under the
  pick on every CI run - NOT VACUOUS, 21 of 35 programs emit
  DIFFERENT machine code under the two allocators - and the four
  coverage tests that pin the PICK's mechanisms
  (jit_xcache_pins, jit_rax_pin_test, jit_range_share_test,
  jit_share_region_clamp) set the lever through `g_jit_off_extra`
  for their duration.

  ⛔ **AND ONLY ONE OF THE THREE IS ACTUALLY THE PICK'S** - this said
  "those mechanisms are the pick's alone" for a day and that was
  WRONG on two counts, both from reading a counter as if it were a
  reach measurement:
   - **xcache is SHARED and LIVE.** Since #123 both allocators bind
     pins through the same `ra.take(CAP_ALLOCATABLE)`; there is no
     separate xcache path, only "the allocator handed out a
     caller-saved register" plus the save/restore
     emit_call_prologue/epilogue already does. The scan reaches it on
     46_matrix_mult (`xcache 1`), the ONLY corpus program that makes
     it do so. Deleting it would forbid the allocator 9 of its 13
     registers - the opposite of what #123 was for.
   - **rax is SHARED and LIVE, and `rax_pin` is the WRONG COUNTER.**
     `rax_pin` counts fragments that RAN with rax pinned (0 - because
     the eviction worked). `rax_retries` counts rax being chosen,
     conflicting, and the chunk re-emitting with it denied: **1 on
     each of 83/82/81_regs_int**, under the shipping allocator. The
     machinery fires; the absence of a pin is its SUCCESS.
   - **ShareSeam / `range_share` IS pick-only**, and structurally so:
     under trans mode `spill_hot = lsra_homes`, so the scan
     substitutes its own overflow plan and the share plan never runs
     (`range_share` 0, `share_clamped` 0 corpus-wide). That is the one
     real deletion candidate if the pick ever goes.

  **THE GENERAL LESSON: a counter that reads 0 may be measuring a
  mechanism that WORKED, not one that never ran.** Ask what the
  counter is bumped BY before concluding a path is dead - `rax_pin`
  and `rax_retries` differ by exactly that, and only the second
  answers "did the rax machinery execute".

  The scan does answer pin pressure differently, which is true and
  was the sound half: 83_regs_int_40 gets `lsra_trans 22` where the
  pick gets `xcache 1`. ⛔ TWO RULES
  it already earned: GP admission needs uses_int > 0 - an int-op
  touch is the TYPE evidence the t_int flush relies on; a ReturnV
  read is weight, never evidence (a ret-only closure slot pinned on
  its ReturnV was flushed t_int over t_func - NotCallableEx + a leak;
  the pick's >= 3 threshold had been carrying this rule silently).
  And a coverage test that pins the DEFAULT allocator's mechanism
  (jit_xcache_pins, jit_hoist_pair_conflict) must force
  g_jit_lsra = false for its duration, or the lever-on suite starves
  its crafted shape.
- **`MYLANG_JIT_FORCE=lever[,...]`** - ignore a lever's COST heuristic
  but NOT its soundness guards, so it engages in shapes it would
  normally decline as unprofitable. This is the half with real catch
  power: it tests a gate's CORRECTNESS independently of its
  PROFITABILITY. `FORCE=flit` is how C4b's "correctness lives in
  emit_call_epilogue, not the gate" claim is checked.
- **`tests/norec_coverage` - the NO-RECORD COVERAGE RATCHET (Net 4,
  built 2026-08-13).** Reads gcov's JSON from the existing `-DGCOV=1`
  lane and reports LINE + BRANCH coverage of the tier's walk /
  reconstruction / verification surface, function by function (the
  `SCOPE` list in the script — **a function missing from it is
  silently ungated**, so add yours when you add one). Exemptions live
  in the SOURCE, as a trailing `/* NOREC-COV-EXEMPT: reason */`, so
  they cannot rot when line numbers shift and the next editor sees the
  claim they must keep true; a marker that is no longer needed is
  reported STALE. gcc's exception edges are excluded by default
  (`--with-throw` to look).
  **The number that justifies the whole thing: a plain `./mylang -rt`
  leaves `norec_walk_chain` at ZERO** — it is gated `!jit_norec_on()`,
  so the project's primary shadow oracle only runs in SHADOW mode,
  which `-rt` does not select. `--run` drives a workload that does
  (corpus_diff `--levers`, Net 3, Net 2, and the deep-switch program),
  taking the surface from 54.8%/47.0% to 77.4%/62.6%.
  **The 100% goal (`--gate`) is NOT met** — see the Net 4 entry in
  `docs/jit-optimizations.md` for what is left and why. CI pins the
  current floor instead (`--min-lines`/`--min-branches`), so the
  surface can only improve.
- **`tests/norec_enum` - the EXHAUSTIVE SMALL-SCOPE ENUMERATION
  (Net 3, built 2026-08-13). NOT a fuzzer:** it emits EVERY program in
  a bounded shape space - depth 1-4 x per-level frame kind
  {plain, try, try/finally, dict-iter} x terminal {int, float, throw}
  x the level a throw is caught at (or uncaught) - and runs each
  through **four** engine configurations (`-tw`, `-nj`, jit,
  `MYLANG_JIT_OFF=norec`), comparing stdout, stderr and exit status
  BYTE-FOR-BYTE. RULE 2 is the spec, and an uncaught throw's rendered
  BACKTRACE is the hard consumer - it is built from the reconstructed
  frames. 2272 programs / 9088 runs at depth 4, ~1.3 min.
  It reports TIER REACH from a sample, so a space that never engages
  the tier says so instead of printing a green zero.
  **It found two real bugs on its first run** - the mixed-kind ret
  audit abort, and the catch-bind ref_slots gap below - neither of
  which `-rt` or `corpus_diff` caught.
  Two axes are deliberately SUBSTITUTED rather than dropped (recorded
  in the script): "cached-call" as a frame kind is unreachable in an
  impure chain by construction, and there is no builtin that captures
  a backtrace without throwing, so capture is covered by every throw
  variant and rendering by the uncaught ones.
  **The three cases the depth bound does NOT cover are enumerated
  explicitly instead** (they are reached by DEPTH, not shape, so the
  generator cannot make them) and are all covered by the
  `norec_segment_boundary` `-rt` check: 12000 levels of mutual
  recursion that throws at the bottom and catches at the top. That
  crosses TWO `SEG_SLOTS` boundaries in every lane and drives the
  native stack to 12001 on the non-sanitized ones (vs the cap of 32
  under ASan, where `ML_NSTACK_OFF` is set). `g_vm_seg_advance` and
  `g_jit_sync_depth_max` (TESTS-only, in `MYLANG_JITSTATS`) make it
  measurable - depth leaves no other trace, and the check ASSERTS the
  boundary was crossed so it cannot decay into a merely-deep test.
  It is an `extra_check`, not a `tests` entry, and that is FORCED: the
  differential reruns `tests` entries in the TREE-WALKER, which
  recurses on the C stack and overflows at this depth.
- **`MYLANG_RECON_AT=N` + `tests/norec_sweep` - the NO-RECORD
  tier's DETERMINISTIC EVENT SWEEP (Net 2, built 2026-08-13).** The
  G1 tier does not write a call record it can REBUILD later, and the
  rebuild runs only where an exception happens to fall - so its
  correctness was tested wherever a corpus throws, and nowhere else.
  `MYLANG_RECON_AT=N` forces a reconstruction at the Nth CALL EVENT
  instead; the driver walks N over a program's whole event count, one
  process per N, in BOTH `MYLANG_JIT_OFF=norec` (records still
  written, so the rebuild is compared field-for-field - the oracle)
  and the shipping config (record-less, where only the record-free
  half can be asserted, but which is the mode that ships AND the only
  mode that walks the real mixed chain - note the Net 1 walk is gated
  `!jit_norec_on()`, so nothing else traverses it there). Every sweep
  run's stdout/exit must match a probe-free baseline, so a probe that
  PERTURBS a program fails too. **Why it earns its keep, watched
  failing:** corrupting the emitted push's `seg_top_before` store by
  one leaves `-rt` GREEN at 1907/1907, `corpus_diff` green, and the
  program printing the right answer, while the sweep fails at N=1 -
  the slot stack leaks a slot per call and nothing else in the tree
  looks. The in-suite seed is the `Net 2` `-rt` entry (a few forced
  events, asserting frames were actually walked); the full sweep is
  the script, ~5.5 min over the default corpus serially - it runs a
  process pool now (`tests/jobs count`), each sweep submitting a
  small window of N values and reading them in order, so it stops
  exactly where the serial walk did and prints the same report.
A fourth - forcing a guarded tier's DECLINE arm so a rare cold path
becomes the only path (the RECYCLE=1 philosophy for the JIT) - is
DESIGNED and NOT BUILT: a first attempt overrode the SHARED
`emit_ref_check`, whose call sites have different fall-through
expectations, and 43_sieve raised OutOfBounds; it needs per-CALL-SITE
opt-in plus a bounded lane (forcing every scalar store through a helper
took `-rt` from 2.6s to over 10 minutes).

**⛔ A JIT PASS OVER A RUN NEVER ANSWERS A PER-ITEM QUESTION BY WALKING
A WHOLE LIST, AND A SET PAID FOR AT EVERY EXIT IS BOUNDED (#34,
2026-10-08).** "O(n^2) over a run's piece count, which is small" was a
comment in the snap; the corpus's largest run is a few hundred ops and
a `nested_fuzz` `main` is 7,862, so the scan, the snap, the region
tests and the interning together took 32 s to JIT one program. Index
the list (per slot, per register, per target pc - docs/jit-optimizations.md,
#34). And every member of `tflush` cost a type store at every exit and
barrier with no `MAX_*`, unlike every other per-exit family (the pins,
C5's releases, the share seams): 210 machine instructions per bytecode
op. **A `nested_fuzz` TIMEOUT whose engines agree is a finding, not
noise** - this one hid both.

**⛔ THE GUARD-ELISION FAMILY IS AN INSTRUCTION-COUNT WIN WITH A
WALL-CLOCK CEILING NEAR ZERO (measured 2026-08-05).** The
specialized-family table fix above is the controlled experiment: it
deleted guards worth **-15% to -32% Ir on six benches** and its
wall-clock is **FLAT** (best-of-9 at table scale: 06_if_branch 1.005x,
03_int_arith 0.995x, 54_mandelbrot 0.983x, 64_struct_create 0.963x;
suite `cur/base` 1.006x, inside the run-to-run spread). The reason is
what the guards ARE: a perfectly-predicted branch over two L1-hitting
loads, with no dependency on the store's data - they retire nearly free
alongside the real work on a wide out-of-order core. This is the
documented instruction-vs-time divergence at its extreme, and it is the
measured argument that killed the first-iteration PEEL (see
plans/archived/typed-invariant-arrays.md: its reach across bench/ is
ZERO guards, and even with reach it would trade real I-cache for free
instructions).
C4d/C4e/C5 stay - they cost nothing and shrink the emitted code - but
**do not push this line further on Ir evidence alone.**

**VM dispatch: `CGOTO` (default 1).** On GCC/clang the VM's dispatch loop
(`vm_run_chunk`) is COMPUTED-GOTO (direct-threaded): a static table of
code-label addresses generated in enum order from `ML_FOR_EACH_OPCODE`
(bytecode.h, order/coverage static-asserted) and a `goto *tbl[op]` at the
tail of every handler (`VM_NEXT`), so each opcode gets its OWN indirect
branch instead of one 92-target switch hub. `make CGOTO=0` (CMake
`-DCGOTO=OFF`) forces the portable `switch` dispatch - the A/B lever, and
what MSVC always compiles (no computed goto there). The SAME handler bodies
compile either way via `VM_CASE`/`VM_NEXT`/`VM_NEXT_COLD` (see vm.cpp's
"DISPATCH MODE" comment; the _COLD variant is a direct-goto trampoline for
the cross-frame exception sites - clang forbids an INDIRECT goto from
exiting a scope with live destructors, which is also why each handler's
terminal dispatch sits AFTER its case braces). Measured (release,
ASSERTS=0, scale 10, best-of-7): ~10% geomean on the dispatch-bound loop
benches (up to -22% on 44_primes_sqrt/07_nested_loops), suite my/py
0.26x -> 0.25x, VM/TW 0.56x -> 0.53x; cachegrind -11-12% instructions and
-25-42% indirect-branch mispredicts on untouched loops.

CMake is also supported (used by CI):
`cmake -DTESTS=1 -DCMAKE_BUILD_TYPE=Debug .. && cmake --build .`
(`-DGCOV=ON` for a coverage build, GCC only). It enables LTO via
`INTERPROCEDURAL_OPTIMIZATION` for the `Release`/`RelWithDebInfo` configs (so
Debug and coverage builds are untouched), portable across GCC/clang/MSVC;
configure with `-DLTO=OFF` to disable. The same `ASAN`/`UBSAN` options exist
(`-DASAN=ON/OFF`), defaulting **on for a `Debug` build** and off otherwise — the
analog of `OPT=0` vs `OPT=1` — and are applied on GCC/clang only (skipped on
MSVC). CMake now also passes `-fwrapv` (non-MSVC), matching the Makefile so the
relied-upon signed wraparound is defined in CMake builds too. It also has the
**`-DASSERTS=ON/OFF`** (default ON; OFF defines `NDEBUG`, and since CMake's
optimized configs add `-DNDEBUG` themselves, ASSERTS=ON appends `-UNDEBUG` to
keep asserts in Release) and **`-DRECYCLE=ON/OFF`** (default OFF) options,
mirroring the Makefile. It ALSO now sets `-Wall -Wextra -Wno-unused-parameter`
for GCC/clang (it set no warning flags before) and **`-DWERROR=ON/OFF`**
(default ON) — warnings-as-errors (`-Werror` / MSVC `/WX`), matching the
Makefile's `WERROR`. CI (`.github/workflows/`) builds Debug+Release ×
g+++clang on Linux (plus a `RECYCLE=ON` lane and an **`lto0` lane** — see the
non-LTO note above), macOS (with libc++ hardening),
and Windows, and runs `./mylang -rt` — correctness only, no timing, so the
lanes carry as many checks as possible.

**THE `Nets` LANE (`.github/workflows/nets.yml`, added 2026-08-13) runs
everything `-rt` is BLIND TO.** Until it existed CI ran `-rt`,
`driver_checks` and `myv_doc_check` and nothing else — the
differential corpus and all four fuzzers only ran when someone
remembered to, by hand. That gap was not theoretical: `corpus_diff`
catches a JIT abort (a mixed-kind call chain tripping `jit_ret_audit`)
that `-rt` passes straight through, and the Net 3 enumeration catches a
`ref_slots` leak that BOTH miss. Its jobs run in parallel with the fast
lanes so an `-rt` failure still reports quickly, and like every CI job
they build with CMake and run their tests through `tests/run --bin` (see
the `tests/run` paragraph below):
- **differential** (Debug, ASan+UBSan+hardening): `corpus_diff`,
  `norec_enum --depth 3`, `norec_sweep`, `bt_oracle` (#38:
  inlining never changes a backtrace), the `vdjcmp` self-test;
- **differential-levers-fuzz** (the same build): `corpus_diff
  --levers` and `nested_fuzz`, the two longest steps, split out so
  the halves run side by side;
- **disasmcheck**, `scripts/disasmcheck --matrix` on a rel-hard build:
  its (configuration, program) items run on a pool, and a rel-hard
  `-vdj` run is 11x faster than a Debug one while emitting every form
  the Debug build does in all 23 configurations except ASan's
  native-stack-off depth check - which the `differential` job's
  `disasmcheck` (Debug, both arenas) covers. It used to be three Debug
  shards, and before that 34 of `differential`'s 57 minutes;
- **all three fuzzers take a FRESH SEED per run** (`--seed
  ${{github.run_id}}`, printed first; a re-run keeps it): with a fixed
  seed every push ran the same programs - a regression corpus, not a
  fuzzer. A failure is a real bug with a reproducible seed, whichever
  push it lands on;
- **myv-fuzz** on BOTH a Debug/ASan and an `ASSERTS=OFF` Release build,
  because those catch different things (a memory error vs. a check the
  debug build was relying on being compiled away). Findings are
  uploaded as artifacts — an image embeds its source path, so a `.myv`
  finding replays from its seed only through `tests/run` on a build of
  the same commit (tests/CLAUDE.md);
- **repl-fuzz** under `RECYCLE=ON` + ASan, the combination this file
  names for the REPL's retained-AST/stale-node class;
- **coverage-gate** — Net 4's ratchet (below).
- **int-enum** — the #107 P3 decision enumerator, tiers 1 and 2 over
  tests/functional on an optimized `ASSERTS=ON` `INT_TESTS` build (the
  REGTRACK net live), after a vacuity guard on `mylang -v`.
**`int-deep.yml` is ON DEMAND (workflow_dispatch):** the enumerator's
tier 3 and `tests/int_select --with-rt`, each an input - minutes
locally, an hour or more on a hosted runner. **It and `mutate.yml` live
only on exp-work, and GitHub's "Run workflow" button exists only for a
file on the DEFAULT branch (master)**, so neither could be started at
all until 2026-11-06. Each now has a `push` trigger limited to its own
file, which registers it with GitHub while every job is skipped on that
event; it is started through the API on exp-work:
`gh workflow run int-deep.yml --ref exp-work -f tier3=true -f
select=true` (and `gh workflow run mutate.yml --ref exp-work`). A new
dispatch-only workflow needs the same registering trigger, and its
jobs the same `github.event_name == 'workflow_dispatch'` guard - an
`always()` job included, which would otherwise run on the push.
(Measured 2026-10-03: the
push workflows finish in Linux 8.7 min, Coverage 3.8, Windows and macOS
2 each, Nets 57 min - all of it `differential`, whose `disasmcheck`
step was 34; that step is its own three-shard job since, which made
Nets 31 min with `differential` at 28 - itself split in two since:
Nets is 18 min.)

**MUTATION TESTING IS ON DEMAND TOO (`mutate.yml`, `tests/mutate`,
2026-10-04).** Coverage says a test REACHED a line, never that it would
FAIL if the line were wrong: `2*x` and `2+x` agree at x = 2. A mutant is
one edit to product code (`<`/`<=`, `+`/`-`, `==`/`!=`, `&&`/`||`, a
negated `if`/`while`, a constant off by one, `true`/`false`) in a COPY
of the tree, rebuilt (`OPT=1 ASSERTS=1 LTO=0 TESTS=1 INT_TESTS=1`) and
run through the stages in order - `-rt`, `corpus_diff`, `int_run`, the
enumerator's tier 1, the fuzzers - stopping at the first failure. A
mutant nothing kills is a SURVIVOR: a missing check. Since the fuzzers
run LAST, "killed by fuzz" is exactly what no deterministic test
noticed - the evidence any decision to cut a fuzzer needs. Test-only
code (ML_INT spans, INT helpers, `#ifdef TESTS`/`INT_TESTS`) is not
mutated, and the pristine build must pass every stage first (else the
stage would kill everything and mean nothing). Hours for a few hundred
mutants, so 8 sharded CI jobs, dispatched after an arc of complex
changes; never locally beyond `--count 2` to check the tool.
**LONG RUNS GO TO A MANUAL CI WORKFLOW, NOT THE LOCAL MACHINE AND NOT
EVERY PUSH (maintainer-set, 2026-10-04).**

**EVERY TEST IS ONE COMMAND: `tests/run` (2026-10-05, after Tilck's
`run_all_tests`; it replaced `run_battery`) - LOCALLY AND IN CI.** A catalog of
TESTS - one run of one tool, each with a TYPE (unit, diff, fuzz, int,
cli, jit, coverage, mutation), a time CLASS (short <= 30 s, med <= 3 min,
long <= 30 min, manual = hours) and the BUILD it needs. A bare
`tests/run` is the quick check (short + med, all on the debug build,
about 4 minutes); `-t long` adds every other build (clang, rel-hard,
release, rna, recycle, both non-JIT builds - those from a COPY of the
tree with jit.h's platform test flipped, never the src/jit.h other
lanes compile - int-rel, int-gcov, cmake-gcov); `-a` the manual ones.
`-l` / `-L` list (`-d` with each test's CASES), `-n` prints every build,
binary check and test command line and runs nothing, `-T` / `-f` / names
select, `NAME@BUILD` runs a test on another build (`rt@clang`),
`--case REGEX` runs some cases of a test (`mylang -rt --only`,
`corpus_diff` / `int_run` / `bt_oracle --only`), and `--sample PCT` a
random PCT% of every selected test's cases, programs or runs, drawn from
`--seed` (`mylang -rt --only-file` takes -rt's; the push rule above
uses 50; tests/CLAUDE.md has how a tool takes part). **CI runs the same
catalog** (2026-10-04): each workflow job builds its binary itself
(CMake mostly, the only place that build system is exercised) and
runs `tests/run --bin LANE=PATH NAME@LANE ...`, so a check CI needs is a
catalog test - with its vacuity guard as a `guards=` entry - never a
workflow shell step (tests/CLAUDE.md has the job map). Builds are made
incrementally under `--build-root` (default `build-tests/`, the
maintainer's - **Claude passes `--build-root build-claude`**, or exports
`MYLANG_TEST_BUILD_ROOT=build-claude`, under the rule above) and each
binary's `mylang -v` is CHECKED against its recipe before a test runs on
it, so a wrong `--bin` or a stale directory is refused, not tested.
Tests run as a dependency graph over `tests/jobs count` cores with
per-test logs (`BUILD_ROOT/test-logs/latest`), timeouts and a PRIVATE
`$TMPDIR` each (`-rt` writes fixed names such as
`/tmp/mylang-myv-corrupt.myv`, so two lanes' suites sharing one `/tmp`
fail each other). A pass is one line; a failure prints the end of its
output, its log and a REPRODUCE line naming exactly the failing cases
(or a fuzzer's seed). The fuzzers get a fresh seed per run (`--seed` to
repeat), and the measured times go to `BUILD_ROOT/test-times.json`.
**`tests/jobs` is the ONE
definition every parallel tool asks:** workers = nproc - nproc/8 where
the idle CPU class is available, nproc - max(2, nproc/8) under the
`nice` fallback (`MYLANG_TEST_JOBS` overrides; a 4-core box ran 2
workers until 2026-11-15), memory caps for concurrent
`-rt` runs and builds (the measured peaks are in the file), and the
priority - each tool re-execs itself ONCE through `jobs run`, which
puts the whole tree in the IDLE scheduling and I/O classes (`chrt
--idle 0`, `ionice -c3`), falling back silently to `nice -n 19` where
those are refused (`MYLANG_TEST_IDLE=0` forces the fallback). A
battery is background work: it must never slow the person at the
keyboard. `tests/nested_fuzz` checks its programs on a thread pool
of that size too (`--jobs`) and prints them in PROGRAM ORDER, so its
report is byte-identical to the serial one for any job count (checked
over 100 programs, and over a sabotaged binary's 13 divergences).

Running scripts:
```
./build/mylang FILE              # run a script; extra args become argv
./build/mylang -e 'EXPR'         # run inline source (-e args concatenated)
./build/mylang -s FILE           # dump syntax tree (const-folded), then ALSO
                                 # the post-optimizer tree (inline/unroll), run
./build/mylang -t FILE           # dump tokens
./build/mylang -nc FILE          # disable const FOLDING (compare -s with/
                                 # without) - NOT const-eval: see #54 below
./build/mylang -ni FILE          # disable function inlining (debug)
./build/mylang -npc FILE         # disable the per-frame pure-call cache
                                 # (recursion still unrolls; for measurement)
./build/mylang --no-opt LIST F   # disable AST transforms (comma-separated:
                                 # licm, slice-hoist, for-range, typed, all).
                                 # The same-binary A/B lever for a pass that
                                 # rewrites the tree - see "Testing an AST
                                 # TRANSFORM": the engine differential cannot
                                 # see a bug in one, so the only oracle is the
                                 # same program with the pass off
./build/mylang --strict FILE     # require every NON-LOCAL to be DECLARED
                                 # above its first use (step 7's opt-in half,
                                 # FIX-2's original shape). Off by default: it
                                 # refuses programs that are CORRECT today -
                                 # "helpers at the top, configuration at the
                                 # bottom" - so it is the place for rules too
                                 # aggressive to impose on everyone. What it
                                 # buys is that UnboundSymbolEx becomes
                                 # UNREACHABLE. FUNC/STRUCT names are exempt
                                 # (they bind at SCOPE ENTRY, #134, so a
                                 # forward call is not a forward reference and
                                 # requiring order would forbid mutual
                                 # recursion), as is a LAZY builtin's argument
                                 # (`isbound(g)` is how a program COPES with
                                 # an order it cannot fix). Measured: 0 of the
                                 # 95 corpus programs trip it
                                 #
                                 # FUTURE (maintainer, 2026-08-09 - agreed as
                                 # an idea, NOT scheduled): make `--strict`
                                 # stronger by requiring define-before-use for
                                 # FUNCTIONS and STRUCTS too, which needs
                                 # FORWARD DECLARATIONS (`func f(x);` with no
                                 # body) to be added to the language first.
                                 # Without them the rule is not compliable:
                                 # mutual recursion is a CYCLE and a linear
                                 # file cannot linearise one, so whichever of
                                 # `ev`/`od` is written second leaves the other
                                 # pointing forward. The motivation would be
                                 # top-down readability discipline (C's rule),
                                 # NOT safety - a func/struct name binds at
                                 # SCOPE ENTRY (#134), so a forward reference
                                 # to one can never raise UnboundSymbolEx and
                                 # ordering it prevents nothing. Note MyLang
                                 # already has ONE such requirement, arrived at
                                 # for a parsing reason: a struct used as a
                                 # TYPE annotation (`P p;`) must be declared
                                 # first, because the parser resolves the type
                                 # name to tell a declaration from an
                                 # expression - while `P(1)` and `P.CONST`
                                 # work forward. Before building it, MEASURE
                                 # how many corpus programs call a function
                                 # declared below them; that number says
                                 # whether the discipline is paid for
./build/mylang -it N FILE        # inline threshold: max inlined body (nodes)
./build/mylang --max-instances N F  # typed instances one template gets
                                 # (default 64); past it a call runs the
                                 # base. Not in the README, by choice
./build/mylang -v                # how THIS binary was built (opt, asserts,
                                 # lto, sanitizers, vm_hardening, cgoto,
                                 # tests, recycle, jit, compiler) - one
                                 # `key value` line each, read from
                                 # COMPILER-SET macros (`__OPTIMIZE__`,
                                 # `NDEBUG`, ...) so it cannot drift from
                                 # what was compiled. Where the compiler
                                 # says nothing, both build systems pass
                                 # one: ML_LTO, and ML_UBSAN (GCC defines
                                 # no macro for -fsanitize=undefined, and
                                 # a gcc debug build said `ubsan 0`;
                                 # driver_checks now checks asan/ubsan
                                 # against the binary's runtime symbols).
                                 # bench/run.py parses it; see the
                                 # ASSERTS=0 rule below
./build/mylang -nr FILE          # COMPILE and validate, don't run: lex,
                                 # parse, infer, AND run_optimizers (#147,
                                 # 2026-08-09 - it used to stop before the
                                 # optimizers, so every diagnostic that lives
                                 # in resolve_names was invisible to it: the
                                 # step 7 prover, the whole WARNING tier,
                                 # FIX-1, the TDZ, the duplicate-decl check.
                                 # `-nr` exited 0 in silence on a program a
                                 # plain run REFUSES, which is backwards for
                                 # the flag a CI job reaches for. It is no
                                 # longer a cheap parse - it is the whole
                                 # compile minus execution.) Exit 1 on a
                                 # refusal, 0 with warnings on stderr
./build/mylang -vm FILE          # execute via the bytecode VM — the
                                 # DEFAULT engine (flipped 2026-07-18);
                                 # kept for pre-flip scripts/CI
./build/mylang -tw FILE          # execute via the TREE-WALKER instead (the
                                 # pre-flip default; still the const-eval +
                                 # REPL engine, and the differential oracle)
./build/mylang -vd FILE          # dump the VM bytecode disassembly (the
                                 # bytecode analogue of -s), exit — disasm.h;
                                 # dumps 100% of the serializable image: the
                                 # custom TYPES (struct defs), every chunk +
                                 # its POOLS (consts/catch_types/…/side tables);
                                 # closures + their capture struct shown, 256-
                                 # color syntax-highlighted on a TTY
./build/mylang -nbi FILE         # disable the bytecode-level INLINER (the
                                 # "splice": a callee's BYTECODE pasted into
                                 # the caller's chunk, so the call protocol
                                 # disappears). DEFAULT ON since 2026-08-02;
                                 # -bi forces it on, MYLANG_BCINLINE=0/1.
                                 # The same-binary A/B lever - the
                                 # un-inlined bytecode is a splice's only
                                 # oracle (plans/bytecode-inliner.md).
                                 # #97: it also splices a VALUE call
                                 # whose callee the analysis names (one,
                                 # or 2..8 as a guard CHAIN - increment
                                 # 2 and #72), main included, behind a
                                 # GuardCalleeV - the
                                 # inline cache (plans/closure-inlining
                                 # .md); MYLANG_BCINLINE_VALUE=0 turns
                                 # that half off alone, and
                                 # MYLANG_BCINLINE_STEP1=0 keeps it but
                                 # restores the staging moves and the
                                 # result copy (step 1's A/B). ⛔ A call-
                                 # PROTOCOL test (frameless, capbase,
                                 # capture forwarding) reaches its tier
                                 # through a closure call the splice now
                                 # inlines: it holds ValueSpliceOff
                                 # (tests.cpp) or it tests nothing.
                                 # A DIRECT call to a TYPED callee is
                                 # inlined too (2026-10-02): each int/
                                 # float parameter binds through
                                 # CoerceNumV - the identity when
                                 # inference proved the argument's kind
                                 # (`call_arg_kinds`), a widening or a
                                 # TypeErrorEx with the argument's caret
                                 # otherwise. MYLANG_BCINLINE_TYPED=0 is
                                 # its A/B; a protocol test that reached
                                 # its tier through `func f(int n)` holds
                                 # TypedInlineOff. ⛔ The inliner trusts a
                                 # global slot's descriptor only for a
                                 # WRITE-ONCE slot (bc_inline_slot_map):
                                 # it pasted a reassigned function's
                                 # DECLARED body until then, a shipped
                                 # wrong answer.
                                 # #97 inc 3: main also splices a call to
                                 # a closure FACTORY (a body that builds a
                                 # closure; its captures follow the splice
                                 # base); inc 5: a closure BUILT IN A LOOP
                                 # that never escapes is scalar-replaced -
                                 # its captures become frame slots and no
                                 # object is built - a slot that may hold
                                 # one of several closures keeps an int
                                 # TAG (MYLANG_BCINLINE_SRA=0 keeps the
                                 # object, MYLANG_BCINLINE_SRAC=0 its move
                                 # collapse; a test of the guards or of a
                                 # spliced make.closure holds SraOff, or
                                 # it tests nothing)
./build/mylang -vdj FILE         # -vd + the native x86-64 disassembly of
                                 # each JIT fragment, interleaved under its
                                 # `enter.nat` line with `; vm pc N` markers
                                 # (`; vm op N` on a fragment whose originals
                                 # were deleted - #56 - naming the op by its
                                 # pre-remap pc; each mark carries a copy of
                                 # the op, so a deleted one is still named).
                                 # IT RUNS THE JIT SEQUENCE A RUN DOES:
                                 # vm_jit_program (vm.h) is the ONE driver
                                 # for a compile, a .myv load and this dump
                                 # - the dump's own copy went stale twice
                                 # (main with no map, no frameless pre-pass)
                                 # and showed a push the run never took;
                                 # pinned by the `-vd/-vdj's driver` -rt
                                 # check and a driver_checks case.
                                 # REPRODUCIBLE: a baked address prints as
                                 # <int-tag>/<addr>/<helper>, so two runs
                                 # and two separately-linked binaries give
                                 # byte-identical output and `cmp` is the
                                 # whole comparison (scripts/vdjcmp).
                                 # MYLANG_VDJ_ADDRS=1 shows the numbers
                                 # when you need one specific pointer.
                                 # Each chunk header adds `; refs:` - its
                                 # ref_slots (and ref_slots_raw when they
                                 # differ), the slots the JIT guards and
                                 # a frame pop releases. -vdj only: a
                                 # compile and its image may disagree
                                 # there, and -vd is the round trip's
                                 # oracle.
                                 # It SELF-REPORTS: a fragment it cannot
                                 # fully decode prints "DUMP IS UNRELIABLE"
                                 # with the undecoded-byte and skipped-mark
                                 # counts, instead of quietly printing
                                 # confident wrong mnemonics (it did that
                                 # for 5543 bytes until 2026-08-17)
./build/mylang -nti FILE         # disable static type inference / checking
./build/mylang -dti FILE   # dump every identifier's inferred type + uses
./build/mylang -dcs FILE   # dump every CALL SITE's CALLEE SET (#116):
                                 # which function(s) the callee expression can
                                 # reach - `direct` / `one` / `many` / `top`
                                 # (unknown) / `none` (nothing can reach here)
                                 # / `builtin` - plus one `dcs-esc` line per
                                 # function whose value left the analysed
                                 # program. Runs inference non-strict and
                                 # exits, exactly like -dti
./build/mylang -a FILE           # analyze: source colored by optimization
./build/mylang -a --no-color F   # same, plain (for piping / diffing)
./build/mylang -T CATS FILE      # trace the compiler's reasoning to stderr
./build/mylang --trace all FILE  # CATS: infer,inline,specialize,template,
                                 # autoconst,autopure,arrays,fold, or all
```
`-T`/`--trace` enables diagnostic trace categories (see `trace.{h,cpp}` and the
REPL `:trace`) BEFORE compilation, so a script run narrates each optimizer
decision to stderr (colored on a stderr TTY). The same categories drive the
`trace()`/`traceoff()`/`tracing()` builtins and the REPL `:trace [<cat>...]
on|off`. OFF by default — zero cost on a normal run (one mask test per guarded
site).
`-dti` runs inference (non-strict) and prints one tab-separated `ti`
record per declared identifier — `name, kind (var|const|param|func), line, col,
const, type, uses(line:col,...)` — then exits without running. It is the audit
tool for the mandatory-`dyn` / type-driven work (see
`plans/archived/type-driven-specialization.md`): used to find identifiers inferred `dyn`
/ `array<dyn>` and decide whether each is justified (annotate with `dyn`) or an
inference gap (fix the inferencer).

`-a` / `--analyze` reprints the source **verbatim** with ANSI colors marking
where each compile-time optimization fired (a legend header is printed; exits
without running; `--no-color` for plain). It is **non-strict** (analyzes code
that a normal run would reject for a bare `dyn`). The legend: **yellow** =
became const-like automatically (an auto-const `var` at decl + folded uses, an
un-mutated parameter, an auto-`pure` function); **green** = a flat (unboxed)
`array<int>`/`array<float>` **or** the `for` keyword of a counted loop that
specialized to a `ForRangeStmt` (the two never collide — one lands on an
identifier, the other on the `for` keyword); **red** = an `array<dyn>`;
**blue** = an inlined call (expression-body or tail); **cyan** = a call
redirected to a `name$sN` specialization clone; **magenta** = a call folded to a
literal at compile time (pure/auto-pure/const-builtin with const args);
**dim** = dead code the optimizer eliminated (a const-condition branch /
`while (false)`). Precedence: call-site (blue/cyan/magenta) > array storage
(green/red) > yellow; a dead range dims regardless. Implementation: a
`Loc`-keyed `AnalysisInfo` (`analyzer.h`) populated by the passes only when
threaded in — array colors from a non-strict inference pass
(`collect_array_analysis`), auto-pure/param from a post-resolve walk
(`collect_resolver_analysis`), the counted-`for` mark from `specialize_types`
(it records `counted_for` for each `for` it rewrites — the analyze pipeline now
runs it last, as `run_optimizers` does, gated on a non-null `AnalysisInfo *` so
a normal run records nothing), and the mutation-time decisions (auto-const vars,
dead code, inlined/specialized/folded) recorded *as they happen* by the parser
(`ParseContext::analysis`), AutoConst, and the Inliner; `mylang.cpp` renders.
Unlike `-s`/`-dti`, the analyze rendering now has a headless `-rt` test
(`analyze:`, via `analyze_and_render` with color on).
`-s` / `-nc` are the two indispensable debugging tools: `-s` shows you exactly
what survived
const-folding (and, after the optimizer runs, a second **"Optimized syntax
tree"** dump showing the post-inline/unroll/specialize AST — the actual node
shapes, e.g. an `InlinedCall(Block(...))`), and `-nc` lets you see the tree as
written before folding. Reach for them whenever behavior surprises you.

**⛔ `-nc` TURNS OFF FOLDING, NOT CONST-EVALUATION (#54, 2026-09-25).** It
was ONE switch (`ParseContext::const_eval`) for two concerns, and turning
it off removed the language's compile-time entities along with the
optimization: `struct S { const Z = K * 2; }` was refused, `P p = P(1);`
said "'P' is not a type", a nested POD field was stored BOXED (a different
`layout()`), `const A = [1]; A[0] = 2;` became legal and `const X = f();`
with an impure `f` compiled. RULE 2 forbids every one of those. The flag is
`ParseContext::fold` now and means exactly: **do not REPLACE a constant
expression by its value** (a call, a subscript, an operator chain, an
expression statement, a `var` initializer, and the CSE that shares them).
Still done either way, because each is part of the program's MEANING:
evaluating and binding a `const` (a scalar const NAME still denotes its
value - that is what a const scalar is, and a pure function body relies
on it), registering a struct descriptor and a pure function, discarding a
statically dead branch (`if`/`while`/`foreach`/`?:`/`??` on a constant -
README *Const evaluation of conditional statements*: its contents are not
checked, so keeping them would refuse programs), EVALUATING each
constant expression, so an error it raises is the same compile error
(`nc_eval_const`), and recording a fixed read's value for its TYPE
(question 22, `Construct::fixed_val`: `K[0]` of `[1, none]` is an `int`
either way). A folded node's absence is visible to exactly one rule,
pExpr14's assignable shape (`K[0]` folds to a VALUE), which reads
`Construct::nc_folds`. ONE exception, `ParseContext::folding()`: a `pure
func` BODY folds either way - it is the const evaluator's own code, and a
const CONTAINER it reads (`len(NAMES)`) is reachable at compile time only
through a folded use, so `const T = f(5);` failed under -nc alone. Nets:
the `parse: -nc ...` `-rt` entry
(`const_fold_equivalence`: fold on/off x both engines, byte-identical
output AND rendered error) and `tests/corpus_diff`'s `-nc` pass.

## Tests

```
./build/mylang -rt               # run the whole suite (needs a TESTS=1 build)
./build/mylang -rt -s            # same, but dump the tree of a failing test
./build/mylang -rt --list        # print every case's name (what [ RUN ] says)
./build/mylang -rt --only REGEX  # run only the cases the regex finds, in all
                                 # five modes; matching nothing is a failure
./build/mylang --weights [N]     # inlining cost-model calibration (any build;
                                 # use OPT=1 ASSERTS=0 for meaningful numbers;
                                 # N iterations per node, default 20M - a
                                 # small N is driver_checks' instant run;
                                 # an N that is not a positive number is
                                 # refused, never the default)
```

**The standalone test tools (`tests/`) have their own
`tests/CLAUDE.md`** - which tool runs where in CI, the progress API every
long tool must serve, the reach-vs-check traps of shrinking and coverage,
the tests/int unit formats, mutate's rules. READ IT before writing or
changing a test tool. `tests/README.md` is the human overview: keep it
plain prose with space-aligned tables, readable on a console, and a `$ `
before each command. The tools have NO extension (755, a shebang); their
shared Python code is `tests/lib/*.py`.

**`--weights` — the inlining cost-model calibration** (`run_weight_bench`,
eval.cpp). Measures the per-node-type eval cost of the tree-walker by building
the AST nodes **by hand in C++** (never parsed, so no fold/inline/specialize can
perturb the measured nodes or the loop count) and timing each in a tight C++
loop; per-node marginal cost is isolated by subtracting child-subtree costs and
printed relative to a slot read. The **CALL** weight is the reference for the
inliner's benefit function (inline a body when the sum of its node weights is
below the call weight — see `plans/archived/function-inlining.md`). Re-run when
the interpreter changes; the weights are tree-walker-specific but the benefit
function is not. Current (`OPT=1 ASSERTS=0`): id/lit/add/cmp ≈ 1,
return ≈ 3, if ≈ 7, assign ≈ 11, **CALL ≈ 21** (×id-read).

**⛔ `-rt` RUNS IN-PROCESS, SO IT CANNOT SEE THE CLI DRIVER (#147,
2026-08-09).** It calls lexer/parser/infer/resolve directly and never goes
through `mylang.cpp`'s argument handling — so a FLAG wired to the wrong side
of an `if` is invisible to every one of its tests. `-nr` ("compile and
validate, don't run") called `run_optimizers` only when it was going to
*run*, which silently skipped the step 7 prover, the whole warning tier,
FIX-1, the TDZ and the duplicate-decl check: `mylang -nr prog.my` exited 0
in silence on a program `mylang prog.my` refuses. The whole suite was green
throughout, and stays green when the bug is reintroduced. **`tests/
driver_checks` (POSIX sh, in CI) is the net** — spawn the binary and
assert the flag's behaviour; reverting the wiring fails 7 of its 9 checks.
**Add a case there when you add or change a CLI flag**, because no `-rt`
entry can cover one.

Tests are **not** a separate framework — they are entries in the `tests` table
(a `static const std::vector<test>`) in `src/tests.cpp`. Each entry is a tuple:
a name, a list of source-line strings, and an optional `&typeid(ExpectedEx)`.
`check()` lexes+parses+evals the joined source lines. A test **passes** if it
throws nothing — or, when an expected exception type is given, throws *exactly*
that type (compared via `&typeid(e) != t.ex`). `-rt` runs all of them and
`exit(1)`s if any fail; `-rt --only REGEX` runs the cases whose name the
regex finds (a `repl:` case by its `repl: ` name) - how `tests/run`
reproduces one failure - and `--list` prints what it would select. Its
options come AFTER `-rt` (it used to run the moment it was parsed, which
silently dropped the documented `-rt -s`). Add a test by
appending an entry to that table (no registration needed). Note the expected
exception is matched against the *static* C++ type; a user-level
`throw <struct>` always surfaces as `ExceptionObject` (a.k.a.
`DynamicExceptionEx`), not a distinct C++ type.

**THE 3-WAY DIFFERENTIAL (maintainer-set, 2026-08-02): the `tests` list
runs in EVERY EXECUTION MODE, but is COUNTED ONCE.** The headline
`Tests passed: N/total` is unchanged (`total = tests + extra_checks +
repl_tests`, the tree-walker pass). After it, `run_tests` reruns the
**same** list — not a new set, so not added to the headline — in each
mode, printing one `Differential (same K tests) - <mode>: M/K` line per
mode. ALL must be green to `exit(0)`:

1. **the AST tree-walker** — the reference. It has NO JIT path: the only
   pipeline is AST → bytecode → native, so this is a JIT-free oracle by
   construction.
2. **the bytecode VM, JIT OFF** (`vm:`) — pure interpreted bytecode.
3. **the bytecode VM, JIT ON** (`jit:`) — native code; the script default.
4. **JIT OFF, splice ON** (`vm:`).
5. **JIT ON, splice ON** (`jit:`) — **the script DEFAULT**.

Modes 1-3 run with the splice OFF (`-nbi`) and 4-5 with it ON. BOTH SHIP
— the bytecode splice went default-ON on 2026-08-02 and `-nbi` turns it
off — so each is a configuration a user can select and neither may be the
untested one. ("The configuration nobody runs" is exactly how a disabled
branch remap survived 39 commits.) Two passes per splice state, not one:
a splice bug can live in the bytecode it PRODUCES (visible with the JIT
off) or in how the JIT CONSUMES it (visible only with it on). The full
suite is green in all five; `-rt` costs ~17s in the debug lane.

**WHY MODE 2 IS NOT OPTIONAL.** With only tw-vs-VM, a codegen bug and a
JIT bug are the SAME SYMPTOM, and a JIT bug that happens to be
unobservable in the default corpus is invisible — which is exactly how a
silently-disabled branch remap survived 39 commits (see the switch
fall-through note under *Invariants & hazards*). Splitting the VM into
with- and without-native says WHICH LAYER broke: PROVEN by injecting a
JIT-only fault (an off-by-one in the loc remap), which fails mode 3
`1483/1486` while mode 2 stays `1486/1486`.

**Mode 3 runs only where `ML_JIT_SUPPORTED`** (jit.h — Linux x86-64
today); elsewhere mode 2 IS what the VM does, so a third pass would prove
nothing, and the summary says so. `check()` dispatches its final run on
`g_exec_engine`, and the harness sets `g_jit_enabled` per mode
(save/restored). A new functional test therefore auto-covers all three
modes with no extra work.

## Benchmarks

> ## ⛔⛔ BEFORE YOU RUN ANYTHING HERE — RULE B1 ⛔⛔
>
> **1. `rm -rf build`** (the maintainer's binary; deleting it before a
> perf run is his 2026-08-12 instruction — it makes a forgotten flag
> FAIL instead of silently timing his program).
> **2. `--mylang build-claude/<lane>/mylang` EXPLICITLY**, every run,
> plus `--baseline` when comparing. `bench/run.py`'s default `--mylang`
> is **`build/mylang`, the MAINTAINER'S binary** — a bare
> `python3 bench/run.py` measures HIS build, not your change, and
> prints a believable geomean you will report as yours.
> **3. READ the `mylang : <path>` header line run.py prints.** If it is
> not a `build-claude/` path, the run is INVALID — discard it.
>
> Full statement of the rule under "CLAUDE BUILDS ONLY UNDER
> `build-claude/`". Two full-suite runs and a reported geomean were
> invalid this way on 2026-08-12; the maintainer's words were "it's
> truly unacceptable". The failure is invisible without step 3 —
> the wrong answer looks exactly like the right one.

`bench/` is a standalone performance suite comparing MyLang against CPython,
construct by construct
(`bench/my/NN_name.my` paired with `bench/py/NN_name.py`; a few MyLang-only
features like const-folding
have no `.py`). MyLang scripts use the `.my` extension. `python3 bench/run.py`
times every pair (best of N), prints a
`my/py` ratio table (the ratio number is colored on a TTY — a green→red
gradient, plain when piped or `--csv`), and
checks the two implementations printed matching results. Each script takes a
`scale` multiplier as its
first argv. It is *not* wired into `make`/CI and has no third-party deps.
`bench/README.md` is also the
written answer to "do MyLang and Python behave the same?": they do *observably*
— assignment aliases,
a slice is a new array when taken and is shared like any array after that
(MyLang via lazy copy-on-write, so read-only slicing is far cheaper),
`clone()` makes a shallow copy and `deepclone()` a deep one — with the
divergences (64-bit wrapping vs bignum,
truncating vs flooring division) enumerated there - both languages keep
a dict's insertion order (#50). (Floats match: both are 64-bit IEEE `double`.)
`bench/verify_semantics.{my,py}` assert that equivalence and must both print the
same line.

**⛔ THE PURE-CALL CACHE IS OFF FOR EVERY BENCHMARK RUN (maintainer-set,
2026-08-16).** `bench/run.py` passes **`-npc`** by default, to the current
binary AND to `--baseline`; `--pure-call-cache` opts back in, and the header
line says which way the run went. **Claude never runs the suite with the
cache on.** Two reasons, both measured:
- **It is not a language comparison.** The per-frame cache memoizes a pure
  call's result within one frame. C++, CPython, Ruby and Lua all re-execute
  the call, so with the cache on a bench that repeats a pure call times
  MyLang's memo table against the other language's real work.
- **It makes `scale` NON-LINEAR, which invalidates the startup
  correction.** `09_fib_recursive` is `for (k...) r = fib(29);` — iterations
  2..N are cache HITS, so it costs **93,116,925 Ir at scale 1 and
  93,121,763 at scale 3**. With `-npc`: 235.6M -> 561.5M, exactly linear.
  The scale3-minus-scale1 correction therefore divided a 4,838-instruction
  delta of cache hits by C++'s real one and produced a recorded
  "09_fib_recursive 6.41x -> 0.09x, FASTER than C++" that was an artifact
  (now marked INVALID in `plans/cpp-gap-ladder.md`). **Only
  startup-correct a bench whose work actually SCALES** — and check that it
  does, rather than assuming.
- **⛔ AN AD-HOC CALLGRIND SCRIPT IS NOT EXEMPT FROM `-npc` (2026-08-29).**
  The rule above is written about `bench/run.py`, which passes the flag by
  DEFAULT — so it reads as a property of the harness, and a one-off
  `valgrind --tool=callgrind ./mylang bench/my/X.my` quietly loses it. That
  happened while measuring #120: 09_fib's scale-3-minus-scale-1 delta came
  out **2,375 instructions instead of 136 million** (a "-0.50%" that was
  really a few thousand cache lookups), and the wrong number was reported
  before the sanity check caught it. **Whatever runs the binary, pass
  `-npc`** — the flag belongs to the MEASUREMENT, not to the harness.

**BENCHMARK-RUN DISCIPLINE — 1-vs-1 BY DEFAULT, the maintainer controls the
deep runs (maintainer-set, 2026-07-19).** Do NOT run the bench suite over and
over on your own initiative — `--repeat 3`, hand-rolled 25x loops, run-after-run
to chase a fluctuating number — it WASTES the maintainer's time. Context: the
`>=2 interleaved runs` rule below was set during the regression-prone AST→VM
CONVERSION, where new bytecode kept introducing regressions and heavy A/B was
warranted. For ordinary OPTIMIZATION work the default is lean:
- **Run the basic 1-vs-1: ONE run before the change (or a series of changes),
  ONE run after — then MOVE ON.** No extra repetitions, no larger scale, on
  your own initiative. Bring the maintainer the data; HE interprets it. You do
  NOT get to re-run because a number looks off or surprising.
- **Escalating to more repetitions / larger scale / a deep perf session is the
  MAINTAINER'S call, not yours.** He decides when to stop and focus on perf; you
  cannot take that initiative. Only run heavier measurements when he explicitly
  asks (and approves the repetitions/scale). The `>=2 interleaved` rule below
  applies to those maintainer-initiated deep sessions (and to conversion work),
  not to routine optimization.
- **If a bench is too noisy to trust, the fix is a more RELIABLE BENCH, not more
  runs.** There is a planned, dedicated effort to LOWER bench VOLATILITY
  test-by-test, with various approaches per bench (bumping the scale of the
  most-fluctuating ones, reducing allocation/OS-interference noise, etc.) — a
  specific work item, done with the maintainer, so each bench gives a stable
  signal from a single run. (TODO, agreed 2026-07-19.)
- **Spend most of your time WRITING CODE and doing FUNCTIONAL testing** (`-rt`,
  the fuzzer, samples, reading the diff for mistakes) — correctness errors have
  been creeping in. Benchmarks are a small, final check, not the main activity.
- **Do NOT revert a change that SHOULD optimize things** — especially one the
  maintainer approved — because a measurement looks neutral. Bring the data and
  let him decide (see the "ask before reverting" convention + the "distrust a
  surprising result" rule below).
- **The other-language bench results are CACHED, and a measure run is
  cache-ONLY (DONE, 2026-07-19).** Python (and now C++, later Ruby/Perl/Lua/…)
  don't change between MyLang edits, so their timings live in a GIT-IGNORED
  `bench/.bench_cache/<lang>.json`, keyed by **(scale, sha1 of the comparison
  SOURCE file)** — NOT a git commit, so a MyLang edit/commit never invalidates
  them; only a scale change or a real `.py`/`.cpp` (or `bench.h`, for C++)
  change does. A normal (**measure**) run re-times ONLY MyLang and reads the
  cache **read-only**: `run.py` checks EVERY selected bench up front and
  **fails fast** if any comparison entry is stale/missing, naming the
  `--recompute` command — it NEVER re-times a comparison inline. Re-timing is a
  **separate, explicit step**: `bench/run.py -cl <lang> --recompute [--filter …]`
  (re)caches the stale entries — or all, with `--force` — then exits
  without timing MyLang. This is the load-bearing fix for a real asymmetry: a
  comparison subprocess re-run inline used to interleave with the variance-
  gated MyLang reps of the *next* bench and perturb them (so a stale Python
  cache made py-mode abort on variance where a fresh cpp cache did not — the
  inline re-run is now impossible). MyLang itself is NEVER cached (its time is
  the whole point). Cuts a normal suite run's wall-time roughly IN HALF.
- **The cache carries a MACHINE-SPEED MARKER, and a mismatch WARNS (2026-07-31,
  warning-only by maintainer instruction — it never blocks a run).** Caching the
  comparison creates one asymmetry the halved wall-time is worth: MyLang is
  timed LIVE and the comparison is read from disk, so a box that is merely
  SLOWER TODAY reads as a MyLang REGRESSION with no code change. That is not
  hypothetical — it cost a full false-alarm investigation: the suite geomean
  read 8.2x where it had read 10.7x, while an interleaved `--baseline` A/B
  proved HEAD was 1.02x FASTER than the 10.7x binary and callgrind Ir was flat
  or better on 13 benches; re-timing the byte-identical `.py` scripts showed
  CPython itself **1.148x slower** than the Jul-20 cache (median 1.205x). So a
  whole-cache `--recompute` stores a `__machine__` entry, and a measure run
  re-times it and prints — above
  the table AND under the geomean — how far off the box is plus the CORRECTION
  FACTOR to apply to the printed "x faster" figures. A cache with no marker gets
  a one-line note. **A PARTIAL recompute (`--filter`, or stale-only) does NOT
  stamp**: most entries would still be from the old machine, and a fresh marker
  would wrongly certify them — a false negative is worse than no marker. The
  lasting lesson: **`cur/base` from `--baseline` is the trustworthy number**
  (both binaries timed interleaved, so drift cancels); my/py alone is not.
  **⛔ THE MARKER ITSELF MUST BE STABLE, AND IT REFUSES WHEN IT CANNOT BE
  (maintainer-set, 2026-10-01).** The first marker (best-of-3 of a 0.1s loop,
  unpinned) read this hybrid box "~14% faster" than the C++ cache's day; a
  full `--force` re-time followed and moved the C++ benches by a few percent
  at most - the marker had measured which CORE it landed on. It is now a
  CONVERGING calibration (`machine_calibration`, method 2): pinned to the
  lowest-numbered P-core other than CPU 0, GC off, a 0.1s warm-up, ~20ms
  samples sized Google Benchmark's way, and sampled until the LOW CLUSTER
  agrees - 5 samples, and 20% of all, within 2% of the fastest (timing noise
  on deterministic CPU-bound code is one-sided, so the fast end is the truth:
  Chen & Revels 2016) - its median is the marker. Measured: 15 runs, all
  converged in ~0.35s, 2.1% spread. **No convergence within 1s, or other
  processes using more than one CPU on average (from /proc/stat) REFUSES the
  run** - and a `--recompute` calibrates BEFORE re-timing anything, so a noisy
  box never writes a cache. A marker from the old method is not compared (a
  note says so) until the next whole-cache re-time replaces it.

**THE FULL-SUITE MEASUREMENT HARD RULE (maintainer-set, 2026-07-16; applies to
DEEP, maintainer-initiated perf sessions — see the 1-vs-1 default above).** Any
claim about a VM perf change is made ONLY from FULL-SUITE `bench/run.py`
runs, BOTH binaries built and run in the SAME session — never from comparing
my/py prints across sessions (the CPython denominator drifts several percent
day to day on this box; it masked a real ~5% Phase-C regression as "noise"
once). Compare the VM WALL-CLOCK per bench (the my column) between the
binaries, plus the my/py geomean, which run.py prints with THREE digits
(0.256x / ~3.91x) for exactly this. For a deep session the maintainer may ask
for >=2 interleaved A/B/A/B runs to cancel machine drift; that is HIS call, not
a routine default. A phase does not land on a probe geomean.

**⛔ bench/run.py DOES NOT PIN A CORE, AND THIS CPU IS HYBRID
(2026-09-26).** A run can land on an E-core, so one bench's wall ratio
can move 30%+ with no code cause: #124(a) read 82_regs_int_25 at 1.38x
and 1.34x SLOWER for -0.8% Ir and a pure register renaming, while
`taskset -c 2 perf stat` (a P-core; `cpu_core/*` counters) gave -3.2%
cycles. A ratio that contradicts both the Ir and the emitted code gets
a pinned cycle count before it is believed.

**⛔ AND A PINNED CYCLE COUNT CAN CONTRADICT THE Ir FOR A REAL REASON
(#97 R1, 2026-09-26).** R1's first version was **10% SLOWER in cycles
for 11.8% FEWER instructions**, reproducibly, against the exact parent
commit. Cause: a hot helper's `*this = LValue()` compiles to two 8-byte
stores of a stack temporary and one 16-byte reload - a BLOCKED
store-forward per call (`ld_blocks.store_forward` doubled; `perf record
-e cpu_core/ld_blocks.store_forward/pp` names the load). **When Ir and
cycles disagree in sign, run top-down (`perf stat -M TopdownL2
--cputype core`) and count blocked store-forwards before anything
else.** The fix was an in-place destructor, and it turned -11.8% Ir into
-15% cycles. Record: docs/jit-optimizations.md, *#97 R1*.

**THE ASSERTS=0 MEASUREMENT RULE (maintainer-set, 2026-08-01).** EVERY
performance measurement — callgrind Ir or wall-clock, a one-off A/B or a
full-suite run — is taken with **`OPT=1 ASSERTS=0` on BOTH sides**. A plain
`make -j` is `ASSERTS=1` (the default), and **an ASSERTS=1 delta CANNOT be
extrapolated to ASSERTS=0**: assertion cost is NOT a uniform multiplier. It
lands unevenly per code path (the per-op `ML_VM_CHECK` tier;
`_GLIBCXX_ASSERTIONS` bounds-checking every `vector::operator[]`), so a change
that MOVES work between paths measures better or worse purely because of where
the asserts happen to sit. This is not theoretical — both directions were
measured on the same day: **#81** read **+0.22%** at ASSERTS=1 and **+1.14%**
at ASSERTS=0 (5x the delta — the nested baseline was the side paying the
hardened access, so removing hardening exposed the flat form's real cost), and
**69_exc_crossframe** read **−2.36%** at ASSERTS=1 but **+0.22%** at ASSERTS=0
— a SIGN FLIP, i.e. a "2.4% win" that was mostly the removal of hardened
container access, not the mechanism it was credited to. Corollary for the
code: with hardening on, `vector::operator[]` in a hot scan is NOT free —
read through `.data()` when you have already proven the range (a flattened
pool indexed with `operator[]` cost +28 Ir per throw versus the nested form
it replaced).

**⛔ RULE B1 AGAIN, BECAUSE THIS IS WHERE THE FLAGS ARE CHOSEN: `rm -rf
build` FIRST, then pass `--mylang build-claude/<lane>/mylang` (and
`--baseline`) EXPLICITLY, then READ run.py's `mylang : <path>` header.
The default is the MAINTAINER's `build/mylang`; a bare
`python3 bench/run.py` times HIS binary and reports a wrong number that
looks right. The build-config gate below checks `opt`/`asserts` — it
does NOT check WHOSE binary you handed it, so passing the gate proves
nothing about this.**

**THE BUILD-CONFIG GATE — AND `--force` IS THE MAINTAINER'S ALONE
(maintainer-set, 2026-08-01).** `bench/run.py` runs `mylang -v` on EVERY
binary it will time (the current one AND `--baseline`) and **REFUSES to run**
unless each reports `opt 1` and `asserts 0` — a mixed-config A/B is exactly
the trap, so the baseline is checked too. The refusal names the rebuild
command. **`--force` skips the gate and is RESERVED FOR THE MAINTAINER:
⛔ CLAUDE MUST NEVER PASS `--force` TO `bench/run.py`.** There is no
situation in which Claude should produce, quote, or record a forced number —
if the gate refuses, REBUILD (`make -j OPT=1 ASSERTS=0
BUILD_DIR=build-claude/perf`) and measure properly. When the maintainer uses
it, a full-width WARNING banner prints at the START and again at the END of
the output (both ends deliberately: this output is routinely piped through
`head` or `tail`, and a reader who sees only one end must still learn the
numbers are invalid).

**THE "PROVE THE CODE RAN + DISTRUST A SURPRISING RESULT" HARD RULE
(maintainer-set, 2026-07-19).** Two joined rules, both learned the hard way in
ONE investigation. **RULE B1 is the third member of this family and the
crudest: before asking whether the code PATH ran, make sure the BINARY
was yours — `rm -rf build`, pass `--mylang build-claude/<lane>/mylang`
explicitly, and read run.py's `mylang :` header line. A run of the
maintainer's binary is not a weak measurement, it is a measurement of
something else entirely.**

(1) NEVER draw a conclusion from a performance measurement until you have HARD
DATA that the code path under test ACTUALLY EXECUTED in that measurement. If
the code *might* not have run, you do not have a result — you have nothing.
INSTRUMENT (a counter, `-vd`/`-vdj` for the `enter.nat`, callgrind) and debug
until you are 100% sure it ran; ONLY THEN measure. **The trap:** a JIT change
was declared "dispatch doesn't matter for dict" from a `MYLANG_JIT=0` vs JIT-on
A/B that came out ~1.00x — but the JIT compiled **ZERO fragments** for that
bench (the store split the loop into sub-MIN_RUN pieces), so BOTH sides ran the
identical interpreted code. "JIT-on == JIT-off" proves NOTHING when the JIT
never engaged; a "neutral" result on an unverified path is INDISTINGUISHABLE
from "the optimization didn't run" — treat it as the latter until proven. This
is the general form of the ref-store-bail lesson (all those "native builtins
are neutral" numbers were interpreter-vs-interpreter).

(2) DISTRUST A SURPRISING RESULT — especially a null/zero one. When I finally
made the JIT engage (nativized the dict store; PROVED it: `native_entries=1`,
`dict_store_calls=1.5M` from native, `compiled_frags=1`) the first wall-clock
A/B came out ~1.00x and I ACCEPTED IT ("dispatch removal changes nothing") — a
SECOND methodological failure. It was WRONG: at low scale + few repeats on an
allocation-heavy bench (1.5M `unordered_map` inserts), timing NOISE swamped the
effect. Re-measured with rigor — 25 runs (min AND median agree at 0.934) plus
the DETERMINISTIC callgrind instruction count (213.6M vs 242.7M = **12% fewer
instructions**, zero timing noise) — the real answer is a stable **~6.5%
wall-clock / 12%-instruction win**. So: (a) a surprising result (0% where the
mechanism predicts non-zero) is a signal to RE-MEASURE, not to conclude; (b)
for a SMALL effect on a NOISY (alloc/cache-bound) bench, best-of-N wall-clock
is unreliable — reach for a DETERMINISTIC metric (callgrind I-refs) and/or many
repeats where min AND median must agree; (c) the removed dispatch was ~12% of
INSTRUCTIONS but only ~6.5% of TIME, because the removed ops are the CHEAP ones
(predicted branches / L1 hits) while the time is the dict's alloc/cache-miss
work — instruction-count and wall-clock deltas differ and BOTH are worth
knowing. Net for the dict tier: dispatch is a real, capturable chunk (~6-12%);
the BIGGER headroom is still the value model (boxing/alloc/refcount, `my/cpp`
~5x in bench/cpp/ → the N7 arc) — but "dispatch is irrelevant here" was FALSE
and was asserted twice without adequate data.

**`--vm` — the bytecode-VM performance gate.** `run.py` measures the VM by
DEFAULT (the binary's default engine since the 2026-07-18 flip); `--vm`
passes the flag explicitly (needed for a PRE-flip binary in a cross-flip
A/B — pass `--vm` on both sides), and `--tw` runs the tree-walker. Combined
with `--baseline <the same post-flip binary>`, `--vm` gives the baseline
`-tw`, so the `cur/base` column and geomean are **VM / tree-walker** (<1 ==
VM faster). This is the
per-phase performance gate for the VM build-out (see "Execution strategy" +
`plans/archived/bytecode-vm.md`): run it release + `ASSERTS=0` at the end of each phase;
a phase must not regress the tree-walker unless the regression is flagged as
temporary + tracked to a later phase that erases it. Phase 0 (pure fallback) is
neutral (geomean 1.00x), as it must be.

## Source layout & compilation model

**Only `src/*.cpp` are compiled** (the Makefile globs them) — twenty-four
translation units:
`lexer.cpp`, `parser.cpp`, `syntax.cpp`, `resolver.cpp`, `inferencer.cpp`,
`eval.cpp`, `types.cpp`, `statictype.cpp`, `trace.cpp`, `coderender.cpp`,
`backtrace.cpp`, `errfmt.cpp`, `highlight.cpp`, `lineedit.cpp`, `replhelp.cpp`,
`repl.cpp`, `codegen.cpp`, `vm.cpp`, `jit.cpp`, `disasm.cpp`, `serialize.cpp`,
`mylang.cpp`, `tests.cpp`, `inttest.cpp` (the intrusive-test core, #107 -
empty unless `INT_TESTS`; its macros are `inttest.h`, its site list
`intsites.h`, its builtins `builtins/inttest.cpp.h`)
(six of them are the REPL — see "The interactive REPL" below; `trace.cpp` is the
diagnostic tracer and `coderender.cpp` the optimized-AST "decompiler", both used
by the REPL; `codegen.cpp`/`vm.cpp` are the bytecode-VM engine and `disasm.cpp`
its text disassembler (`-vd`) — see "Execution strategy" — added by the glob,
nothing to register).

- `mylang.cpp` — CLI entry point, arg parsing, the top-level `try/catch` that
  turns thrown
  `Exception`s into formatted error output (`dumpLocInError` prints the source
  line + a `^` caret).
- `lexer.cpp` / `lexer.h` — `lexer(src, start_line, tokens)` appends tokens for
  a WHOLE source buffer (not one line): it scans `src` in a single pass,
  tracking the current line + line-start offset so each token's `Loc` is
  (line, column). Scanning the whole buffer is what lets a **string literal or a
  `/* */` block comment span newlines** (the embedded `\n` is ordinary content;
  the line just advances). Callers join their source lines with `\n` and lex
  once (`mylang.cpp`'s `lex_all`/`source`, the REPL's per-input `source`,
  `tests.cpp`'s `check`); `start_line` lets the REPL continue line numbering
  across inputs. `#` is a line comment; an unterminated string / block comment
  at EOF throws `InvalidTokenEx` with `unterminated=true` (the REPL reads that
  flag to keep the input open for more lines).
- `parser.cpp` / `parser.h` — recursive-descent parser, const-folding woven in.
  `pBlock()` is the
  entry point.
- `numtext.h` — the one reading of a number written as text (header-only):
  `numtext_int` / `numtext_float` take the WHOLE string in a literal's
  spelling and report ok / bad / overflow / underflow. The parser's
  literals and the `int()` / `float()` builtins both call it; README's
  `int(value)` / `float(value)` are its spec.
- `funcdesc.h` — **`FuncDescriptor`**, the SERIALIZABLE runtime function
  identity (name/params/captures/frame data/purity/chunk pointer), plus the
  `DeclType`/`SymKind`/`ResolvedSym` enums it needs (moved here from
  syntax.h). The runtime call model reads ONLY this - see the value-model
  section and plans/archived/vm-ast-free-runtime.md.
- `orderedmap.h` — **`OrderedHashMap`**, the dict's map (#50): a chained
  hash table whose entries also form an INSERTION-ORDER list, which is what
  every walk over a dict follows. See the `DictObject` bullet under
  *Copy-on-write containers*.
- `cyclewalk.h` — **THE CYCLE GUARD** (header-only, plus
  `cyc_keep_until_exit` / `cyc_release_kept` in eval.cpp): the container
  keys, path stacks, pair stack and copy stack every recursive walk over a
  value graph uses, so a value that contains itself cannot send one into
  infinite recursion. A new such walk must use it - see the ⛔ bullet in
  *Copy-on-write containers*.
- `syntax.h` / `syntax.cpp` — the `Construct` AST node hierarchy, its
  `serialize()` (what `-s` prints), and `clone()` (a deep copy of a subtree,
  used by inlining; pure virtual so every concrete node must provide one — see
  the `clone_as`/`copy_base_fields`/`clone_ops_into`/`clone_elems_into`
  helpers). Also `desugar_named_call` (over a `ParamSpec` view) — the shared
  named-argument → positional rewrite used by both the parser and the
  inferencer (see *Static type inference*).
- `resolver.cpp` / `resolver.h` — `resolve_names(root)`, a post-parse pass that
  assigns function
  params slot indices for O(1) access at runtime (see the value model section).
  Optional and always
  safe: anything it leaves unresolved falls back to the runtime map lookup. The
  same file also hosts the **auto-const** folder (the `AutoConst` class), run at
  the end of `resolve_names` (see the const-evaluation section), and the
  **inliner** (the `Inliner` class), run after it (gated by `-ni`; see the value
  model section / `plans/archived/function-inlining.md`), and the **parameter
  escape analysis** (`stamp_noescape_params`, last — see below).
- `eval.cpp` — the `do_eval()` bodies: the actual tree-walking interpreter.
- `types.cpp` — the single TU that stitches the type system and builtins
  together (see next section).
- `statictype.cpp` / `statictype.h` — the **static-type lattice** for type
  inference
  (`StaticType`/`StaticTypeArena`:
  `resolve`/`unify`/`assignable`/`join`/`equal`/
  `to_string`). Distinct from the runtime `Type *` ops table — this is what the
  compile-time inferencer reasons over (type variables, nullability `opt`,
  structural array/dict/func shapes). See `plans/archived/type-inference.md`.
- `inferencer.cpp` / `inferencer.h` — `infer_types(root)`, the **whole-program
  static type inference + checking** pass (see the dedicated section below).
- `calleeset.cpp.h` — **THE CALLEE-SET ANALYSIS** (#116), `#include`d once
  at the end of `inferencer.cpp` (the `.cpp.h` convention below; it needs
  `TypeSym`/`FuncInfo`, which live in that file's anonymous namespace). It
  answers ONE question - *which function does this expression evaluate
  to?* - as a set or ⊤, keyed by PROGRAM LOCATION rather than by type.
  See the dedicated section below.
- `backtrace.cpp` / `backtrace.h` — `format_backtrace()`, which renders an
  `Exception`'s captured call-stack (see the error model section).
- `analyzer.h` / `analyzer.cpp` — the `AnalysisInfo` `Loc`-keyed annotation
  collector + `AnnoKind` for the `-a`/`--analyze` colored optimization view, and
  the shared `analyze_and_render` pipeline and `render_analysis` renderer (used
  by both the `-a` file driver and the REPL `:analyze`). The collectors live in
  the relevant passes (`collect_array_analysis` in `inferencer.cpp`,
  `collect_resolver_analysis` in `resolver.cpp`, the counted-`for` mark inside
  `specialize_types` in `inferencer.cpp`, mutation-time records in
  `parser.cpp`/`resolver.cpp`). See the `-a` description under "Build & run".

**The `.cpp.h` convention.** Files under `src/types/` and `src/builtins/` (and
`src/calleeset.cpp.h`) are named `*.cpp.h` and are
`#include`d *once* into one TU (`types.cpp`; `inferencer.cpp` for
`calleeset.cpp.h`). Each starts with a comment: "this is NOT a
header file… it's a
C++ file in the form of a header, just because it's faster to compile it this
way." So `types.cpp` is
the one TU that compiles every `TypeXxx` class and every `builtin_xxx`. When
adding type or builtin
code, put it in the matching `.cpp.h` and rely on it being pulled into
`types.cpp` — it will not
compile standalone, and there is nothing to add to the Makefile.
`builtins/reflect.cpp.h` holds the **runtime reflection** builtins
(`globals`/`typestr`/`kindstr`/`signature`/`layout`/`specializations`) and the
shared `reflect_*` rendering helpers (signature/type strings) the REPL's
introspection commands reuse; it is `#include`d last (after the other builtins)
so it can call `arr_elem_at`. See `plans/archived/repl-introspection.md`.
**`reflect_decl_annot` is the ONE rendering of a declared annotation** (`P p`,
`array<int>? a`, `opt int o`): `signature()` reads it through
`ParamDesc::sig_type` - set by `sync_params`, stored in a `.myv` (v36), since
a loaded image has no AST to render from - and the decompiler (`:show`'s
parameters and declarations) calls it directly, so the two cannot drift.
**`layout(S)` returns a structured value, not a string** — a **native composite
type** (`StructLayout`, holding an `array<StructField>`), the first of the
reflection objects. The two native `StructTypeDef`s are built in C++
(`native_struct_field_def`/`native_struct_layout_def`, `eval.cpp`), the
inferencer registers them in `struct_by_name` (`setup()`) and types `layout()`
via `builtin_result`, and `reflect_make_layout` (reflect.cpp.h) constructs the
boxed instance. `Type` objects (the `type()`/`decltype()` return value, see
*Compile-time TYPE QUERIES*) reuse this same mechanism — design record:
`plans/archived/reflection.md`.

**Why so many headers are templates.** `type.h` (`TypeTemplate`),
`sharedarray.h`
(`SharedArrayObjTempl`), `shareddict.h`, `exceptionobj.h` are templated *not*
for genericity but to
break a circular include order: they need `EvalValue`/`LValue`, which need them.
`evalvalue.h`
instantiates them with concrete types via typedefs
(`typedef TypeTemplate<EvalValue> Type;`,
`typedef SharedArrayObjTempl<LValue> SharedArrayObj;`, …). Treat these typedefs
as the real types.

## The pipeline

**lexer → recursive-descent parser (with const-folding woven in) →
type-inference + checking → name-resolution pass → typed specialization →
tree-walking evaluator.**

Type inference runs *between* parsing and `resolve_names` (on the clean,
un-inlined tree); the typed-node *specialization* it enables runs *after*
`resolve_names`. Both are gated by the CLI's `-nti` and on by default. See
"Static type inference" below.

**Implicit top-level `var` (`mark_implicit_globals`, `resolver.cpp`).** A tiny
pre-pass run by every driver right after parse and *before* inference (script
`mylang.cpp`, REPL `repl.cpp`, and the `-rt` harness's `check()`), so it is NOT
gated by `-nti`. It scans the root block's **direct** statements and, for a
plain `name = expr` (`Expr14`, `op == assign`, bare `Identifier` lvalue) whose
name is not yet declared and is not a builtin, **sets `pInDecl` on that node** —
turning it into an ordinary `var` decl that every later pass already handles (no
other change anywhere). Only the OUTERMOST scope qualifies (a nested block /
function body still needs `var`). The "already declared" set is built forward
(explicit decls, func/struct names, earlier implicit vars) seeded with `known` —
empty for a script, the prior-input globals (runtime + const scopes) for the
REPL, so a later `a = 2` re-targets the existing global instead of re-declaring
it. See README *Declaring variables*.

**The post-inference optimizer pipeline is one shared function,
`run_optimizers` (`resolver.cpp`/`.h`): `resolve_names` (slotting + auto-const
+ inlining + specialization) then `specialize_types` (M8).** Both drivers call
it — the script path (`mylang.cpp`) with `repl_mode=false`, the REPL
(`repl.cpp` `do_eval`) with `repl_mode=true` + the prior-input scope — so the
REPL transforms the tree EXACTLY like a script (only the inference *front* end
differs: one-shot `infer_types` vs incremental `ReplInfer::check_input`, both
built on the same `Inferencer::infer_one`). A new pass added to
`run_optimizers` reaches both identically — the REPL's optimization parity is
not maintained by hand. Likewise the `-a`/`:analyze` collect-and-render
pipeline is one shared `analyze_and_render` (`analyzer.cpp`).

### Lexer

Produces a `vector<Tok>`. A `Tok` is `{ TokType, Loc, value/op/kw }` where
`TokType` ∈ {integer, id,
op, kw, str, floatnum, unknown}. Operators (`Op` enum, `operators.h`) and
keywords (`Keyword` enum,
`lexer.h`) are recognized via `std::map`s built once from the `OpString` /
`KwString` arrays — keep
those arrays index-aligned with the enums if you add tokens. `invalid_tok` is
the EOF sentinel.
Chars are 8-bit; **no Unicode** (deliberate, to stay small). A **trailing `!`**
is part of an identifier (Ruby/Scheme "bang" convention, e.g. `get!`), but only
when it is not the start of `!=` — so `x!=y` still lexes as `x != y`.
**The lexer scans the whole buffer in one pass** (see the file bullet above): a
`lexer_ctx` tracks `cur_line`/`line_start` and stamps each token's start `Loc`
into `tok_loc` when it begins (so a multi-line string reports the loc of its
**opening quote**, not its close). Two **multi-line constructs**: a `"..."`
string keeps embedded newlines in its value (the `string_view` spans them —
which is *why* the lexer must see the whole buffer, not a line at a time), and a
`/* ... */` **block comment** (`skip_block_comment`) is skipped across lines.
`/*` can never be valid code (there is no unary `*`), so adding it broke
nothing. Both throw `InvalidTokenEx` with **`unterminated=true`** at EOF if not
closed (vs. a malformed token like `2_`, which is `unterminated=false`); the
REPL's `is_incomplete` returns that flag to keep reading. `#` line comments and
the trivial value paths are unchanged.

### Parser — operator-precedence ladder

Binary-operator precedence is encoded as a ladder of parse functions
`pExpr01 … pExpr14`, each
producing a matching AST node class `Expr01 … Expr14`. **The numbering has
gaps** — only
`02,03,04,05,06,07,08,09,10,11,12,14` carry real operators (the level numbers
match C precedence; an unused level is skipped):

- `pExpr01` — primaries + postfix chains: literals, `()`, `[...]` array, `{...}`
  dict, identifiers, then any run of call `(...)`, subscript/slice `[...]`,
  member `.id`. A call's argument list is parsed by `pArgList` (not the generic
  `pList`), which also accepts **named arguments** `name: value` (label = a bare
  IDENT followed by `:`, one-token lookahead) — see the inferencer's
  `lower_named_args` and README *Named arguments*. A trailing **`++`/`--`**
  (`Op::inc`/`Op::dec`) after the postfix chain makes a **postfix**
  `IncDecExpr`. **Optional member access** `a?.b` (`Op::qmdot`, a new 2-char
  token) sets `MemberExpr::optional`: `do_eval` returns `none` when the base is
  `none` (else the member); the inferencer types it `opt(member)` and the check
  pass skips the non-opt-base requirement for it. Each `?.` guards only its own
  base (an all-optional chain `a?.b?.c` short-circuits; a plain `.c` after `?.`
  is not guarded — a deliberate simplification vs JS's whole-chain guard).
  Optional subscript/`?.[`/optional call `?.()` are not implemented.
- `pExpr02` — unary `+ - ! ~` (right-recursive, so `!!x`, `-+x` work); `~` is
  bitwise NOT here (the same `Op::bnot` token is the `dyn` alias in a *param*
  position, but that is handled in `pFuncParam` before any expression, so they
  never collide). A leading **`++`/`--`** makes a **prefix** `IncDecExpr` (so
  `--1` now lexes as decrement-of-`1`, a compile error like C — not `-(-1)`)
- `pExpr03` — `* / %`
- `pExpr04` — `+ -`
- `pExpr05` — `<< >> >>>` (shift; `>>` signed/arithmetic, `>>>` unsigned/logical)
- `pExpr06` — `< > <= >=`
- `pExpr07` — `== !=`
- `pExpr08` — `&` (bitwise AND), `pExpr09` — `^` (XOR), `pExpr10` — `|` (OR)
- `pExpr11` — `&&`
- `pExpr12` — `||`
- **`pExprCoalesce`** — null-coalescing `a ?? b` (right-assoc; `Op::coalesce`),
  between `||` and the ternary
- **`pExpr13`** — the ternary `cond ? a : b` (right-assoc else: `a?b:c?d:e` ==
  `a?b:(c?d:e)`; the middle is a full `pExpr14`, bounded by `:`). Fills the
  long-unused level-13 gap — exactly where C puts the conditional operator. Both
  reuse the existing `?`/`:` tokens; only `??` is a new token. `pExpr14`'s lside
  now enters at `pExpr13` (so every condition/slice/element reaches them). Both
  const-fold (a const cond → the taken branch; a const `??` lhs → lhs/rhs); the
  AutoConst analogue is in `fold_reads` (`resolver.cpp`), which **must** descend
  into `TernaryExpr`/`CoalesceExpr` (it has no generic fallthrough — a missing
  case silently fails to fold their children).
- `pExpr14` — assignment `=  +=  -=  *=  /=  %=  <<=  >>=  >>>=  &=  |=  ^=`
  (the compound set is defined ONCE, `compound_assign_base` in operators.h —
  the parser's accept list, the inferencer's typing, both engines' RMW
  dispatch, the codegen lowerings, the REPL continuation sets and the disasm
  spellings all ask that function), plus `var`/`const` decls and id-list
  targets. A compound lowers byte-identically to its spelled-out
  `x = x OP rhs` (pinned by test); the shift/bitwise compounds are int-only
  like their binary forms. The lexer's maximal munch probes 4 chars first
  (`>>>=`), then 3, then 2.

`pExprGeneric<ExprT>` implements the common left-associative chain: it collects
`(Op, operand)` pairs
into a `MultiOpConstruct`, evaluated left-to-right in `do_eval` by mutating an
accumulator
(`val.get_type()->add(val, rhs)`, etc.). `pBlock` is the entry point; `pStmt`
dispatches statements
(`if`/`while`/`for`/`foreach`/`func`/`try`/`throw`/`return`/braced
block/expression-statement).

**`func f(x) => expr` is parse-time SUGAR for `func f(x) { return expr; }`.**
The parser's arrow branch (`pAcceptFuncDecl`) desugars immediately — the body
is ALWAYS a `Block` (one body shape everywhere: the VM compiles every function
body to a chunk; no later pass needs an expression-body special case; the
synthetic `ReturnStmt`/`Block` carry the expression's locs so carets and
backtraces are unchanged). The passes that OPTIMIZE the sugar look through the
wrapper via **`func_expr_body(fd)`** (`syntax.h`: the inner expression iff the
body is exactly `{ return <expr>; }` — hand-written or desugared, the two
spellings are deliberately indistinguishable; tag-based, no dynamic_cast):
the EXPRESSION inliner's classification + splice (`inlinable_decl`, the clone
/ size gate / per-param use counts all run on the inner expr, so the `-it`
threshold measures what it always measured), `do_func_call`'s direct-eval
fast path (the tree-walker evaluates the inner expr with no Block loop /
FlowState round-trip — skipped under `-vm` when the body's chunk exists,
which is the native form of the same body), and coderender (a single-return
body renders back as `=> expr;`). Two Inliner rules keep the engines
disjoint and sound: a func registered in `funcs` (the `-it`-gated expression
engine) stays OUT of `block_funcs` (block-inline is CALL_WEIGHT-gated and
would bypass `-it`; a single-return body the expr engine REFUSES — a
recursive one, for the unroll; a param-mutator — still reaches the block
engines), and **`refold` never folds a LAZY builtin call**
(`defined`/`isconst`/`isconstdecl` — `defined(g)` tolerates an UndefinedId
arg, so a cctx eval "succeeds" and would answer a RUNTIME-order-dependent
question at compile time; exposed by an inlined `return defined(gg)` body).

**Bitwise / shift operators (`~ & ^ | << >> >>>`) are int-only.** New `Type`
virtuals `band`/`bor`/`bxor`/`shl`/`shr`/`ushr` (binary) and `bnot` (unary) —
base `Type` throws `TypeErrorEx`, only `TypeInt` implements them, so a `float`
operand (which `num_bin_op` routes to `TypeFloat`) raises a type error; a `bool`
promotes to `int` first like the other numeric ops, and the result is always
`int`. `>>` is a SIGNED (arithmetic, sign-extending) right shift, `>>>` the
UNSIGNED (logical, zero-filling) one (JavaScript semantics). The shift bounds /
sign handling live in **`bitops.h`** (`bit_shl`/`bit_shr`/`bit_ushr`: count must
be `>= 0` or `InvalidValueEx`, a count `>= 64` saturates to `0` / sign-fill
instead of UB) — shared by `TypeInt` AND the **M8** unboxed path so they compute
identically. M8: the BINARY bitwise nodes (`Expr05`/`08`/`09`/`10`) specialize
into a `TypedScalarExpr` (`Cat::arith`, the int `eval_int` loop, which gained
the `band`/.../`ushr` cases) — so a bit-manip tight loop is unboxed (~2x over
`-nti`); unary `~` (an `Expr02`) stays the boxed path. The inferencer's
`binop_result`/`unary_result` type them (int, int/bool operands; a float is
`dyn` → the check pass reports "operator does not apply"). Precedence matches C
exactly (see the `pExpr0N` ladder above), including the `a & b == c` →
`a & (b == c)` trap.

A `fl` bitmask of `pFlags` (`pInDecl`, `pInConstDecl`, `pInLoop`, `pInStmt`,
`pInFuncBody`,
`pInCatchBody`) is threaded through every parse function and gates legality:
`break`/`continue` only
under `pInLoop`, `return` only under `pInFuncBody`, `rethrow` only under
`pInCatchBody`, and
`var`/`const` set `pInDecl`/`pInConstDecl` so `pExpr14` knows to *declare*
rather than *assign*. **A function literal's body starts from none of
them** (`body_fl` in `pAcceptFuncDecl`, 2026-10-11): inherited, a `break`
in a lambda inside a loop and a `rethrow` in one inside a catch body
parsed (the codegen then refused them, NotLoweredEx), and a lambda in a
`const` declaration's rvalue took its own `var t` for a const.

### Const-evaluation — the central design feature

Constants are evaluated **at parse time**, like C++ `constexpr`. This is the
project's defining trait
and it lives *inside the parser*. Mechanics:

- `ParseContext` owns a chain of **const `EvalContext`s** (`const_ctx`).
  `pBlock` pushes a fresh
  nested const ctx on entry and pops it on exit, so the const scope chain
  mirrors lexical scope.
- Every `Construct` carries an `is_const` flag, propagated bottom-up: a node is
  const iff all its
  children are const. String literals are const; `var`/freshly-declared
  identifiers are not.
- As soon as the parser finishes a const node, it evaluates it against
  `const_ctx` and calls
  **`MakeConstructFromConstVal()`** to replace the subtree with a literal node.
  **The literal keeps the SPAN of the node it replaces** (and
  `cse_materialize` gives a baked literal its expression's span) - until
  2026-10-05 it was span-less, so an error about a folded argument had no
  location and the call stamped the whole argument list (`str(f, 65)`
  underlined `f, 65`, in every engine). That function inlines
  `int`/`float`/`none`/`str` unconditionally, and `arr`/`dict` only when
  `process_arrays` is set — in which case it bakes the whole value into **one
  `LiteralObj` node** (`syntax.h`), not one literal per element. (It stores
  a self-contained copy - `make_const_clone` for a read-only result,
  `v.clone()` otherwise - so a small slice of a huge const array doesn't pin
  the huge buffer. A value that CONTAINS ITSELF is the exception: `clone()`
  of a ring is its one-step unrolling, so a folded `var r = mk();` and the
  same call at run time compared and printed differently (RULE 2); it is
  baked by `make_mutable_clone`, a cycle-preserving deep copy - which
  keeps every dict's order, since a dict iterates in insertion order and a
  copy inserts in that order (#50; a hash-ordered rebuild once reordered
  the print of a folded dict, which `corpus_diff`'s `-nc vs default` pass
  caught).) `LiteralObj`
  carries an **`immutable`** flag. The materializer sets
  it when **either** the target is a `const` decl (`fl & pInConstDecl`) **or the
  value itself is already read-only** (`is_readonly_value()`). The second case
  is how **const-ness propagates**: a slice/element/result derived from a const
  is read-only, so `var s = y[1:3]` (with `y` const) keeps `s` read-only —
  `var` only makes the *name* rebindable, not the value mutable. (This mirrors
  runtime, where the value carries the flag; a *fresh* literal isn't read-only,
  so `var a = [1,2,3]` stays mutable.) `LiteralObj::do_eval` (`eval.cpp`) then
  either:
  - for an `immutable` result: hands out the **deep read-only** value (baked via
    `make_const_clone()` — every array/dict in it, recursively, is flagged
    read-only — and shared, since it can't be mutated), so it is immutable
    through *any* alias (e.g. a non-const function parameter, or a `var`); or
  - for a mutable result: a *fresh, fully-mutable deep copy* via
    `make_mutable_clone()`, exactly what the old per-element
    `LiteralArray`/`LiteralDict` produced at runtime — a `var` bound to it must
    be writable, and re-evaluating the node (loop body, function called twice)
    must not see a prior mutation.

  Direct reads of a const symbol (`y[k]`, `len(y)`) still fold to literals at
  parse time; the runtime read-only flag is what additionally enforces
  immutability through aliasing (see the copy-on-write section). `LiteralObj` is
  `is_const` but deliberately **not** a `Literal` (which in this codebase means
  a *scalar* literal — see auto-const's `is_scalar_literal`), so an array/dict
  value is never mistaken for a promotable scalar.
- **Scalars vs. containers (`ShouldConstSymbolExistAtRuntime`).** Const scalars
  are inlined
  everywhere and their declaration is dropped from the runtime AST entirely (the
  decl parses to a
  `NopConstruct`, which `pBlock` discards) — `-s` shows them simply gone. Const
  **arrays, dicts, and
  funcs** are *kept* as real runtime symbols (declared once), because inlining a
  million-element array
  at every use site would be wasteful; operations on them like `arr[2]` or
  `len(arr)` still get
  const-folded to literals though.
  **A const bound to a BUILTIN (`const L = len;`) is dropped like a scalar
  (#94)**, so its read must be something that stands at run time:
  `pAcceptId` replaces it by `builtin_ref` (parser.cpp), an Identifier
  naming the builtin with `Identifier::builtin_only` set. A parameter may
  share the builtin's name (`func f(len) => L(len)`), so EVERY pass that
  resolves a name must ask the flag first: the resolver binds it to the
  builtin table's slot, the inferencer to no user symbol,
  `Identifier::do_eval` (parse time, a pure function run then) to
  `const_builtins`, and the inliner's `substitute` never pastes an
  argument for it. A capture of it
  gets the synthesized `var dyn L = len` (H2), and a store into it is
  CannotRebindConstEx (`pRefuseUnassignable`, the multi-assign target
  check). It was "Undefined variable" wherever a read was not folded.
- **Const-expression de-duplication (CSE).** The three sites that bake an
  array/dict (`pAcceptCallExpr`, `pAcceptSubscript`, the `pExpr14` decl-rvalue)
  go through **`cse_materialize()`** (`parser.cpp`) instead of calling
  `MakeConstructFromConstVal` directly. It builds a canonical string key for the
  expression (`cse_key`/`cse_key_rec`: identifiers resolved to their const
  `LValue *` so shadowing can't alias; only cheap leaves — ids and scalar
  literals — are eval'd, structural nodes recurse without evaluating; a
  `CSE_KEY_CAP`-byte cap bounds key cost and skips huge literals) and looks it
  up in **`CseCache`** (`parser.cpp`), a stack of `unordered_map<string,
  EvalValue>`
  scopes pushed/popped by `pBlock` in lockstep with `const_ctx`. On a hit it
  shares the already-baked **deep read-only** value (no re-eval, no re-clone) —
  this is why two identical const exprs report equal `intptr()`. On a miss it
  bakes via `make_const_clone` and caches the value *only when it is read-only*
  (the sole safely-shareable case; mutable `var`-bound literals are never
  cached/shared). **A value frozen only because its TARGET is a const**
  (`const X = f(A);`, `f` returning a fresh array) is cached for CONST
  targets alone (`CseCache::Entry::any_target`): a `var` hitting it got
  the constant's read-only value, so an earlier identical `const` decided
  whether `append(y, 3)` worked, and `-nc` disagreed (2026-10-08). Popping a scope with its block is what stops a freed block's
  reused stack addresses from colliding with a live key. `pExpr14` skips
  re-materializing an rvalue that is *already* a `LiteralObj` (a subscript/call
  result baked at its own site), so the de-dup lives at one layer and no double
  clone happens. CSE is a pure optimization (miss == old behavior); its win is
  compile time + memory, not runtime speed (folding already makes each use a
  literal). `bench/52_cse_dedup` and the `CSE:` tests cover it.
  `cse_materialize` is PIMPL-friendly: `CseCache` is forward-declared in
  `parser.h` with an out-of-line `~ParseContext()`.
- **⛔ A BAKE MUST NOT FREE A FUNCTION THE BAKED VALUE STILL NAMES (#47,
  2026-09-25).** A `pure func` LITERAL is const, so `[pure func(a, b) => a
  < b]` (and a dict, a struct `const` member, a mutable `var` bake) folds
  to ONE `LiteralObj` holding a FuncObject - whose `FuncDescriptor` is
  owned by the literal's `FuncDeclStmt::desc_owner`, INSIDE the subtree
  the bake replaces. The replaced subtree used to die with it: the
  inferencer's baked-value walk (`cs_eval_value`) read the freed
  descriptor (ASan, every engine) and codegen had no body to compile.
  It presented as an INLINING bug because it hid one - `sort(xs, OPS[k])`
  holds no function literal after the fold, so the inliner splices the
  body. Now `cse_materialize` (and the struct-const path) DETACH every
  literal the value names into `ParseContext::baked_funcs`, and `pBlock`
  re-inserts it as a plain expression statement just before the
  statement that baked it - same scope, so its body resolves as it would
  have in place, and every later pass sees an ordinary lambda. `pure`
  forbids captures, so evaluating it earlier is unobservable. A literal
  the value does NOT name (`sort([3, 1], pure func..)` bakes ints) still
  dies. (A struct const member holding a function is storable in a
  `.myv` since v20's table of contents, #52.)
  **THE SAME UAF HAD A SECOND, UNRELATED PATH - the one #47 was reported
  as.** `for_each_child_of` (inferencer.h), the "COMPLETE" walker that
  `vm_compile`'s `collect_funcs` uses to decide which bodies to compile
  and which descriptors the program takes, inherited the inferencer's
  choice to treat a `TypedScalarExpr` as a LEAF - right for the
  inferencer (its passes run before M8), wrong on the FINAL tree. So a
  lambda under one (`sum(xs, func..) + 1`; an inlined `f(x) + 1` whose
  `f` was a lambda argument, as with `sort` in a caller's loop) was never
  compiled or owned, and the AST teardown freed its descriptor under the
  closure the VM then built - `-nj` and the JIT only, and invisible to
  `-rt`, whose harness keeps its AST. The exported wrapper descends a
  `TypedScalarExpr` now. **A walker exported as COMPLETE must be complete
  over the tree its CALLERS walk, not the tree its owner walks.** Both
  paths are pinned by `tests/functional/28_func_literal_lifetime.my`
  (and path 1 by the `baked pure func literal` `-rt` entry).
- **Statement folding:** an `if` with a const condition is replaced by just its
  taken branch; a
  `while`/`foreach` proven to never execute (const-false condition / const-empty
  container) is dropped.
- **`pure func`s are the escape hatch.** `pure func f(...)` parses with
  `is_const = true` and is
  registered into `const_ctx`, so it *can* be invoked during const-eval (a plain
  `func` cannot). Pure
  funcs may not have a capture list and see only consts + their own params -
  the consts in scope at the DECLARATION: a FuncObject created in a const
  scope remembers it (`FuncObject::const_scope` + the scope's
  `EvalContext::scope_alive` token, #38 B), and a const-eval call parents
  its body there while the scope is alive. The root const ctx holds only
  builtins, so parenting to it (as before) lost every const container and
  every other pure func (`const Z = f(1)` with `f(i) => A[i]` failed). A
  `CallExpr` folds when
  the callee and all args are const — that's how
  `sort(arr, pure func(a,b) => a<b)` runs at parse time.
- **⛔ A USER FUNCTION THE PARSER RUNS, RUNS TYPED (question 5, decision
  A, 2026-10-18; README *A call at compile time computes what it computes
  at run time*).** Parse-time const-eval runs before inference exists,
  and inference's stamps CHANGE what a run computes (a local's
  `decl_type` widening, `ret_coerce`, a literal's `arr_hint` /
  `elem_coerce`, a store's `rv_coerce` / `val_widen`, a template
  instance) - so an untyped constant call gave another answer than the
  same call at run time, and `-nc` disagreed with the default (RULE 2).
  Once `do_func_call` has bound the arguments, `pt_try_typed` (eval.cpp)
  hands the call to parser.cpp, which builds a SYNTHETIC PROGRAM: clones
  of the functions the call reaches by name, each const it reads, each
  struct as a NON-OWNING `StructDeclStmt` (`def` set, `def_owner` null),
  and the call. It runs `infer_parse_time` over it (strict, checks on,
  then `propagate_decl_types`, the resolver's decl_type propagation done
  through the inferencer's own symbol links, since `resolve_names` does
  not run here), marks every function in it
  `FuncDescriptor::parse_typed` (COMPILE-only, never stored), and binds
  its declarations under a const root OF ITS OWN (the builtins only;
  `EvalContext::pt_copy`) - the REPL keeps its consts in the parser's
  root, where declaring one was a store into it. Two forms:
  - **A call the PARSER makes runs AS WRITTEN** (`pt_typed_written`; the
    `CallExpr` is `dispatch_call_value`'s `pt_call`): the callee and
    argument EXPRESSIONS are cloned, and a const holding a FUNCTION is
    declared by a clone of its OWN INITIALIZER (`pt_note_const` keeps it
    in the declaring scope's `EvalContext::pt_inits`, `dyn` as declared).
    That is what makes a FUNCTION VALUE arrive as it does in the program,
    which is what decides whether inference instantiates a template for
    it: through a name bound to it (`const G = show`, `pick(true)`, an
    argument) the program redirects the use to an instance; out of a
    const container (`OPS[0]`, `const dyn F1 = first()` where `first()`
    returns `OPS[0]`) it cannot - a baked value - and the template runs
    untyped. Neither the `dyn` keyword nor "called by name" decides it;
    both were tried and each got one shape wrong. **A BUILTIN call the
    parser makes runs as written too when its arguments name a user
    function** (`pt_args_name_function`: a function literal, or a name
    bound to a function - `dispatch_call_value`'s builtin branch): the
    builtin then calls the copy's function, whose parameters inference
    typed from the CONTAINER's element type - by value, `map(pure
    func(opt v) {...}, [1, none])` typed `v` from the value 1, `int` where
    the program has `int?`.
  - **A call a RUNNING function makes runs BY VALUE**
    (`pt_typed_value`: a call through a value inside a body, a callback
    a builtin calls inside a body, a call at a copy's own top level):
    the copy is called by the function's name with the values as
    literals (a function by its name, a BUILTIN by `pt_builtin_name`),
    and a TEMPLATE reached that way runs untyped, as the program runs
    one it reaches through a value.
  Rules, each watched failing: the by-value cache key is the decl's
  `node_id` plus each argument's STATIC type (and the ids of any function
  in it), the written one the call's `node_id`; a result holding a
  function value of a copy runs the call untyped instead (its
  descriptors die with the cache - `pt_result`); a struct DECLARED INSIDE
  a copied function is the program's own, since a clone shares its
  definition (below; tests/functional/119); the cache is cleared when
  the outermost `pBlock` exits (`ParseContext::block_depth`) and in
  `~ParseContext`, because the copies and the noted initializers are AST
  the `-vm` teardown's `live_nodes == 0` proof counts; a copy's own root
  is `pt_copy`, or a written call through a baked value recursed forever;
  the switch is `EvalContext::parse_typed` on the const ROOT, set by the
  ParseContext ctor, the REPL, and the script driver to
  `!opt_no_type_infer` - under `-nti` both compile-time and run-time
  calls run untyped, and `-rt` cannot see that wiring (`driver_checks`
  does). A by-value call given a struct TYPE passes it by its name,
  declared in the copy (a `dyn` value, as in the program - #95). Not
  typed (the call runs as before): guards no program reaches. The known
  gap, documented: a type the program JOINS over the whole program (an
  un-annotated `opt` parameter, a lambda's unless written as a builtin's
  argument, a template's instance through a value, made only when every
  call through it agrees) is decided by this call alone - where the
  value is needed while compiling (a const initializer, a decided
  condition, a struct's const member) and for a join reached only
  inside the called function. A constant call in an expression is
  folded after inference instead (#96, below), and runs when the program
  types it otherwise. Nets: the
  `parse: a function the parser runs runs typed` `-rt` entry (counters
  `g_pt_runs` / `g_pt_untyped` prove the copy ran, or was declined),
  the `repl:` cross-input case,
  `tests/functional/97_parse_time_typed.my`, a `driver_checks` case.
- **THE PROVER: a call that is GUARANTEED to fail is a COMPILE error
  (step 7 tier 2, `prove_unbound_calls` in resolver.cpp).** An
  unconditionally-evaluated call to a function that unconditionally reads a
  global declared further down can only ever raise `UnboundSymbolEx`, so it is
  refused — **even inside a `try`** (maintainer's call; the two exception
  kinds exist so this is expressible, `UseBeforeBindingEx` being the
  uncatchable compile one). **The whole soundness argument is one idea: only
  UNCONDITIONAL code counts, on BOTH sides** — a false "provable" refuses a
  program that would have worked, which is worse than a late error. So
  `for_each_unconditional`'s exclusion list IS the proof: if/loop bodies,
  catch/finally, ternary arms, `??` and `&&`/`||` tails, a function body, and
  **a lazy builtin's argument** (`isbound(g)` is how a careful program AVOIDS
  this error — counting it as a read refuses the code that got it right).
  Two traps: `for_each_child` does NOT descend into `Block` or `Expr14`
  (`walk()` handles them), so a generic descent silently stops at
  `var t = f();`; and it runs on the **CLEAN tree, before AutoConst and the
  inliner**, because whether a program COMPILES must not depend on which
  optimizations ran (RULE 2) — after DCE, `if (false) { fetch(); }` would
  compile while `-nc` refused it; after the inliner, the analysed shape would
  differ between `-ni` and the default.
  **IT IS TRANSITIVE** (2026-08-09): the globals a call can reach are a
  FIXPOINT over the CALL GRAPH (`build_reachable_reads`), not a one-level look
  at the callee's own body — `outer` calling `fetch` which reads `g` is
  proven, where before the two-hop program compiled and died at run time while
  the one-hop one was refused. A fixpoint and not a walk **because mutual
  recursion makes the graph cyclic**, and a cycle has no traversal order. ONE
  switch keeps the error tier sound: `unconditional_only` picks the walker, so
  with it BOTH the reads and the CALLS are the unconditional ones and a global
  enters a set only if every step from the call to the read is guaranteed — a
  conditional link ANYWHERE drops the case to the warning tier, and all three
  positions (outer call, inner call, read) are pinned.
  **IT SEES THROUGH A WRITE-ONCE NAME** (#140/#146, 2026-08-09):
  `var f = fetch; var t = f();` is refused exactly like the direct `fetch()`
  spelling, at the top level and through a call hop alike
  (`index_func_aliases` + `callee_of`, consulted by BOTH tiers and by the
  fixpoint's call edges). Three rvalue shapes name one function: a top-level
  NAMED func, a LAMBDA literal (`var f = func() { return g; };` — then the
  lambda is the whole call graph, so `build_reachable_reads` must iterate
  the alias TARGETS and not just the name index, and the cheap early bail
  must ask about both or a program with no named function is skipped
  entirely), and a CHAIN (`var f2 = f;` — free, because the index is built
  in statement ORDER, so each link sees the one above it, which is also
  exactly when it holds that value).
  Sound for the same reason AutoConst's promotion is: the declaration is the
  ONLY write, so wherever the name is bound at all it holds that one
  function — proven from the write counters the resolver has already
  collected (`writes[slot] == 1` for a main-frame local, absence from
  `reassigned_globals` for a global), and a reassignment at any depth in any
  scope disqualifies it. A capture cannot defeat it: captures are BY VALUE.
  **The decline direction is the one that matters** — a false alias refuses a
  program that RUNS (`var f = fetch; f = other; f();` where `other` never
  reads the global), which is why the write-once sabotage is watched failing
  on a case that asserts its own result, not merely that it compiled. One
  deliberate limit stays silent: a top-level call ABOVE the binding is left
  alone (the failure there is the unbound NAME, and reporting what it will
  later hold would name the wrong cause — the TDZ already refuses it). A
  callee that needs a real callee-SET analysis to bound — a container
  element (`ops[0]()`), a parameter, an alias declared inside a body — is
  not proven, but it IS reported by the warning tier's weak arm below.
- **`isbound(name)` — the TDZ pair's runtime half (#131 step 6).**
  `defined(name)` asks whether the name EXISTS (true throughout its scope,
  ABOVE the declaration included — the name is declared, merely unbound);
  `isbound(name)` asks whether its declaration has RUN. LAZY (unevaluated
  argument — `mark_lazy_builtin` + the F1 rule: callable directly, never a
  value), and its argument must be an **identifier** (or `none`), checked by
  `Inferencer::stamp_lazy_calls`. **Three things a future reader will get
  wrong:** (1) the arg-shape rule must be a COMPILE error, because the runtime
  body's own throw is the tree-walker's answer while the no-fail codegen
  refuses the shape (`NotLoweredEx`) — an engine divergence; (2) it must run
  UNGATED, not inside `reject_dev_builtins` (which the `-rt` harness and the
  REPL skip wholesale via `g_dev_builtins_allowed`, so a check placed there is
  invisible to every test) nor behind `checks_enabled` (`-nti` must not turn a
  syntactic rule off); (3) the FIX-1 exemption is NARROWER than the TDZ one —
  every lazy builtin is exempt from BOTH (`no_tdz_check` and `no_undef_check`),
  so a name declared NOWHERE answers `false` rather than erroring. That was
  the reverse until 2026-08-09, when the maintainer made the short form the
  point: `isbound(x)` ALONE is the feature test, where the conjunction
  `defined(x) && isbound(x)` used to be required. The typo hazard it accepts
  is one `defined()` already had, so the two lazy queries are now consistent.
  `isbound` is a #135 NARROWING GUARD for the same reason — without that, the
  `print(x)` inside `if (isbound(x)) { ... }` would still be refused and the
  short form would not work at all.
  `builtin_isbound` reads `sym` off the Identifier and never evaluates it —
  evaluating an unbound global throws the very `UnboundSymbolEx` the call
  exists to avoid. The lexical kinds fold in `try_fold_isbound`; a GLOBAL is
  the one runtime query and reuses `DefinedGlobalV` (which `defined` no longer
  reaches, since a declared global folds to `true`).
  **⛔ A LAZY CALL IS RECOGNIZED BY ITS BINDING, NOT ITS NAME
  (2026-11-13).** The resolver and AutoConst asked the callee's NAME, so in
  a program with its own `func defined` (or a parameter, a variable of a
  lazy builtin's name) `defined(zork)` compiled and called the BUILTIN -
  `false` - and the REPL folded `defined(p)` to `true` over an earlier
  input's function. `stamp_lazy_calls` (the same structural walk, which
  knows the REPL's earlier inputs and runs under `-nti`) stamps
  `CallExpr::user_callee`, and every resolver site asks
  `lazy_builtin_callee(call)` - the FIX-1 exemption, the #135 guard, the
  prover's argument skip, the folds and refold's no-fold rule. A new site
  that treats a lazy call specially asks it too.
- **⛔ A DECLARATION BEATS THE CONST BUILTIN IT SHADOWS (#133, 2026-08-09).**
  `pAcceptId` used to resolve a name straight to a const builtin without ever
  asking what the program declared, so `func abs(x){return 42;}` gave
  `abs(-1)` == **1** (the builtin, folded) and `abs(runtime(-1))` == **42**
  (the function) — the same call, two answers, and a RULE 2 violation (`-nc`
  printed 42 twice). It hit five shapes: the func name used after OR before
  its decl, a param in a `=> expr` body (which folded `<builtin> + 1` into a
  COMPILE error), a lambda param, and a foreach loop var.
  The fix is **`ParseContext::shadowed`** (parser.h): names that also name a
  const builtin, which `pAcceptId` refuses to const-resolve. Two feeders,
  deliberately different in reach — a **token PRE-SCAN in the ParseContext
  ctor** for every `func NAME`/`struct NAME` in the stream (whole-parse, since
  #134 binds those at SCOPE ENTRY so a use ABOVE the decl already means the
  user's function, which a single-pass parser cannot know at the use), and a
  **scoped push/pop** for params (`pAcceptFuncDecl`, around BOTH body forms —
  the `=> expr` sugar never reaches `pBlock`) and foreach vars. `pBlock`
  pushes a scope in lockstep with the CSE cache. A `pure func` is NOT
  shadowed: it IS the const evaluator's own binding and must keep folding.
  The pre-scan is intentionally over-broad (a nested `func abs` shadows the
  name everywhere): shadowing only ever COSTS A FOLD, never an answer, since
  the resolver then binds the name correctly at run time — so when in doubt,
  shadow. **A `var`/`const` of that name is still refused outright**
  (`CannotRebindBuiltinEx`, `declExprCheckId`); this rule is for the forms
  that were always allowed.
  **AutoConst's call fold had the same hole (2026-10-06):** it evaluates a
  constant-argument call in `cctx`, which holds the const builtins BY NAME,
  and the program's own function cannot be registered under a taken name -
  so `func top() {...} top()` ran the builtin (InvalidNumberOfArgsEx in
  every engine), as did `top(1)` under `-nti`. A call whose callee resolved
  to a user symbol named like a const builtin is not folded now.
  **AND A USER CONST IS SHADOWED THE SAME WAY (H1, 2026-10-06).** The set
  took only CONST BUILTIN names, so `const K = 5; func f(K) => K + 1;`
  folded the param's reads to 5 - a wrong answer in EVERY engine. The
  feeder `shadow_add` now records any name the const scope binds
  (**`ParseContext::const_binding(uid)`** walks the `const_ctx` chain: a
  const builtin in the root, a user const, a pure func, a struct name), and
  two more sites feed it: a **catch variable** (a `shadow_push`/`pop` around
  the catch body) and a closure's **captures** (added with the params - the
  capture-list identifiers themselves are parsed by `pIdentifier`, which
  never const-resolves). AutoConst's twin: a callee resolved to
  `SymKind::local` or `SymKind::capture` is not folded either (`pure func
  a ..; func f(a) { return a(2); }` ran the OUTER `a`). The cost is a lost
  fold of a captured const CONTAINER's reads, deliberately: the capture is
  rebindable. **And in TYPE position too (2026-10-07):** `P p;` inside
  `func f(P)` resolved the outer struct - `lookup_struct_type` ignored the
  set; it asks `is_shadowed` now, and the error says why (`not_a_type`:
  "a parameter ... named 'P' hides the struct"). A per-name check is
  exact here: the ctor pre-scan adds an entry only for a builtin's name,
  which no struct can take. **And ACROSS REPL INPUTS (2026-10-11):** the
  pre-scan sees only the input being parsed, so after `func abs(x) =>
  42` a later input's `abs(-3)` folded to the builtin's 3 while
  `abs(runtime(-3))` gave 42. Every REPL parse goes through
  `ReplEngine::Impl::bind_parser`, which also feeds the set each
  run-time global an earlier input bound under a const builtin's name.
- **A CLOSURE CAPTURING A CONST SCALAR GETS A SYNTHESIZED `var` (H2,
  2026-10-06).** A const scalar has no run-time symbol (its decl is
  dropped, `ShouldConstSymbolExistAtRuntime`), so `func [K]` snapshot
  nothing - "Undefined variable". `declare_captured_const_scalars`
  (parser.cpp, run right after the capture list is parsed) pushes
  `var K = <value>` - SAME name - into `ParseContext::baked_funcs`, and the
  innermost `pBlock` re-inserts it before the statement holding the
  closure (the #47 mechanism), so a closure in an `if` condition or a
  brace-less body lands before that whole statement.
  **⛔ An ARROW body `=> expr` is its own block for these statements
  (2026-11-16):** it is parsed by `pExpr14`, never `pBlock`, so what its
  expression pushed went to the ENCLOSING block, before the statement
  holding the arrow function - outside the body that reads it. `func()
  => func [K] () => K` in a function body was "Undefined variable 'K'"
  (the middle function cannot see the enclosing function's local), and a
  named arrow function - or, since question 21, a `const` bound to a
  pure one - called above its line read the synthesized global before
  its statement ran (UnboundSymbolEx); the braced spelling of each
  worked. `pAcceptFuncDecl`'s arrow branch now takes the entries its
  expression pushed, with a `cap_const_decls` scope of its own, and puts
  them before the `ReturnStmt` (such a body is then no `func_expr_body`,
  exactly like its braced twin). A new way to parse a function body
  takes its own baked statements too.
  **`ParseContext::cap_const_decls`** (one vector per `pBlock` in
  progress, and per arrow body) dedupes per block - two captures of one
  const in one block would otherwise be AlreadyDefinedEx. Every OTHER
  read of K is still folded by the parser, so the synthetic var is read
  only by capture snapshots; AutoConst cannot promote and drop it (it is
  captured, `prescan_blocked`); the capture is shadowed in the body
  (H1), so `K++`
  changes the closure's copy. Skipped for a shadowed name (a param or loop
  variable is a run-time binding already), a const builtin (it has a
  builtin slot) and a value no literal can hold - a struct NAME, whose
  hoisted global slot is its run-time symbol (a null rvalue there crashed
  the parser). Rejected designs, both for their blast radius: a
  "constant" capture KIND (capture kinds are branched on in ~12 places
  including the JIT's lean closure paths and the bytecode inliner, plus a
  `.myv` change), and a hidden-named outer var with a "capture source"
  field (every consumer of a capture's outer name would need it). Visible
  side effects: `-s` / `:show` show the synthetic `var K = 5`, and in the
  REPL it lands in the run-time map, so `cmd_globals` lists the CONST
  scope first and skips a run-time entry of the same name.
- **A CONST MULTI-DECLARATION BINDING A CONTAINER (H4, 2026-10-06).**
  `const a, b = [[1], [2]]` was DROPPED: the assignment's value is none,
  so the scalar test said "no run-time symbol" and reading `a` was an
  undefined name. The
  decl is kept now when ANY target is bound to a container, and in a kept
  one each SCALAR target becomes a `_` placeholder - the invariant **a
  const scalar never has a run-time symbol** must hold here too, or a
  capture of it (H2's `var c`) collides with the kept `c`
  (AlreadyDefinedEx). The rvalue literal stays a literal (unpacked as
  written, F6), but each ELEMENT is baked deep read-only with
  `cse_materialize`, as `const a = <element>` would bind it - the VM
  appended to a fresh mutable array where the tree-walker refused.
- **A CONST MULTI-DECLARATION IS UNPACKED AS WRITTEN (H7, 2026-10-06).**
  **`LiteralArray::unpacked`** (syntax.h, stamped by `pExpr14` on an
  IdList's literal rvalue, `var` or `const`) stops the parse-time
  `const_values_widen`: `const x, y = [12, 2.5]` gave `x` the float 12.0
  where the `var` form gave 12 (the run-time paths were right already -
  the inferencer's `lit_coerce_by_parent`).
- **An explicit `pure func`'s name is a CONST binding in the REPL (H3,
  2026-10-06)** - `FuncDeclStmt::do_eval`'s map path emplaces it const
  (`desc->explicit_pure`), as a struct name already was, so `a = 3` is
  CannotRebindConstEx at run time there (a script refuses it at compile
  time, G3). Redefinition still works: `allow_redeclare` erases first.
- **Early failure:** exceptions raised *during* const-eval propagate immediately
  and are *not*
  catchable by script `try/catch` (the parser never enters a const assignment
  inside a try). This is
  intentional — const errors should fail the build, not be swallowed - and
  it is the language rule (question 6, decision A, 2026-10-20), in a branch
  that never runs too. The message says so: a CATCHABLE run-time kind
  (DivisionByZeroEx, OutOfBoundsEx, a thrown struct) that reaches the
  script driver before the program runs (`mylang.cpp`'s `compiling`, false
  from the first `vm_run` / `eval` / image load) or a REPL input's
  parse/check/optimize phase (`format_compile_error`) gets
  `format_const_eval_note` (errfmt.cpp; `format_exception` prints it when
  its `compiling` argument says so - the driver's flag, true for a REPL
  compile error), which names `runtime()`. A plain compile error (a type error, a syntax error -
  `Exception::is_catchable()` is false) and an uncatchable one get no
  note. Only the driver knows the program has not started, so its wiring's
  net is `driver_checks` (and the `repl:` case); the rule's is the
  `errfmt:` `-rt` check.
- A const decl in `pInConstDecl` whose rvalue isn't actually const throws
  `ExpressionIsNotConstEx`.
- **⛔ A CONSTANT CALL IS FOLDED AFTER INFERENCE, NOT WHILE PARSING (#96,
  2026-10-21; a BUILTIN call too since 2026-11-14).** Folded while
  parsing, the call was gone
  from the program inference typed, while `-nc` kept it: a parameter the
  program JOINS over its call sites (an `opt` one, a lambda's) missed its
  argument - `pure func o(opt v) => str(v); o(2.5); o(int(runtime(2)))`
  printed `2` where -nc printed `2.000000` - and a type error or a warning
  about the call landed on another call (RULE 2 in all three). So a folding
  parse, outside a const declaration and a pure function's body (where both
  runs fold or bake), leaves an expression holding such a call in place
  (`pDeferFold`, parser.cpp, at the five fold sites - the call, the
  subscript, the operator chain, the declaration's rvalue, `pExprTop`):
  EVALUATED, for its errors and its value, with `Construct::defer_fold`
  set and the literal in `Construct::late_fold`. `Inferencer::
  apply_late_folds`, the last step of `infer_one` (and of its `-nti` early
  return), swaps the literal in for each outermost such node when
  `late_fold_fits`: the literal's type is the node's, for a call each
  argument fits its parameter as is (a converting bind runs the body with
  another type than the parse did), EVERY deferred node inside it fits
  too (its value was computed from theirs: `str(id(2) + 1) == "3.0"`),
  and no function literal is written inside it (inference may name it
  from elsewhere - a callee stamp - so it stays; no test can see that
  rule today). Otherwise the node runs, as under -nc; AutoConst may
  still fold it, with the program's types. The replaced subtree is
  RETIRED. `-s`'s first dump (before inference) shows such a call
  unfolded. Net: `const_fold_equivalence` (`-rt`, which compares the
  warnings now too) and `tests/functional/100_fold_after_inference.my`.
  **A BUILTIN call defers the same way** (it used to fold while parsing):
  inference typed its VALUE, which is exact where the builtin's rule is
  not - `get(D, "a")` was an `int`, not `int?`, so `g + 1` compiled where
  -nc refused it, and `dict(pairs)` was `dict<str,int>`, not `dict<dyn,
  dyn>` (typestr, keys()' storage, an error's wording; tests/functional/
  118). A value the fold would not bake - an ARRAY outside a declaration,
  `sort(K)` inside `sum(sort(K))` - is kept as a WITNESS
  (`Construct::late_fold_witness`): late_fold_fits reads its type, so the
  enclosing call still folds, and apply_late_folds never swaps it in.
  Without it the enclosing fold was refused and bench/my/52's loop sorted
  on every iteration. Two more rules came with it: a swapped literal
  standing for a call that builds to its place's storage (`keys`,
  `values`, `map`...) is REBUILT in the hint set_array_repr_hint stamped
  on the call's arguments - the swap runs after that pass, so without it
  tests/functional/109 failed again; and a function literal written as a
  BUILTIN call's argument does not block a late fold (no builtin keeps
  its argument, and a result naming a function keeps no literal), or
  every constant `map(pure func.., K)` ran at run time.
  **Three things the parse-time fold gave that the deferral must keep,
  each lost at first (2026-11-14):** the bake goes through the CSE cache
  (`cse_materialize_core`'s `deferred` argument - `var a = get!(E, "k");
  var b = get!(E, "k");` name ONE read-only array, as under -nc; a value
  naming a function is not cached there, since the node that owns the
  literal stays in the tree and may still be dropped); `var dyn d =
  range(3)` puts `general` on the call's arguments in pExpr14, where the
  builtin and the late fold's rebuild read it (inference stamps the same
  from the type, and with `-nti` nothing else does - the parser's
  stamp_literal_annot only sees a baked literal); and **a `??` the parser
  decides marks the left side it keeps `Construct::never_none`**, which
  `type_of` strips `opt` from: the kept node stands for the whole `a ??
  b`, and as a deferred `get()` / `find()` call (or any constant
  expression under -nc) its own type is `int?` - `var n = get(D, "a") ??
  0; n + 1` was refused in every mode. ⛔ The mark is set only for an
  expression of constants and builtins (`pValueIsTypingFree`: no user
  function called, named or written in it): a pure function's body is
  typed by the program, so its run-time value may be `none` where the
  parse-time one was not, and stripping `opt` then put a none in a slot
  typed int under -nc (watched). `pf(D) ?? 0` therefore stays `int?`,
  as it was. A new parser fold that keeps a NODE where it used to keep a
  literal must ask what the literal's exact type was standing in for.

`-s` (with vs. without `-nc`) is the way to *see* all of the above happening.

**Auto-const (`AutoConst` in `resolver.cpp`).** A post-parse folding pass that
does for plain `var`s what the parser does for `const`. It runs at the end of
`resolve_names()` (so it can use the resolver's per-slot write counts and
slot identity). For each function (and the top-level "main"), it:
- **promotes** a `var` that is *write-once* (`slot_writes[slot] == 1`, i.e. only
  the declaration writes it) with a constant **scalar** initializer into a
  compile-time constant (keyed by slot), drops the declaration, and folds every
  use to the literal — cascading in declaration order, so a `var` derived from
  earlier auto-consts also promotes. Uses are folded in every read position,
  including a `return` expression (`fold_child` handles `ReturnStmt` explicitly:
  it's a plain `Construct`, not a `SingleChildConstruct`, so `fold_reads` skips
  it — without that a promoted `var` used only in a `return` would
  have its decl dropped but the use left dangling as an undefined variable);
- **folds** all-literal arithmetic/logic/comparison (`MultiOpConstruct`) to a
  single literal, reusing the interpreter (`mo->eval(&cctx)` against a const
  `EvalContext`);
- **short-circuit / identity folds** a logical op with const LEADING operands.
  mylang's `&&`/`||` yield a **bool** (not the operand, unlike Python — `false
  || 5` is `true`, not `5`), which shapes the rules. A const that **determines**
  the result — `false && rest` → `false`, `true || rest` → `true` — folds the
  whole expression to that bool (sound regardless of `rest`: it is
  short-circuited, so never evaluated - including its side effects. **That
  claim was FALSE until #138**: only the FOLD skipped `rest`; the runtime
  evaluated every operand, so the same operator behaved differently depending
  on whether const-eval could see the left side - a RULE 2 violation this
  paragraph was quietly asserting away. `&&`/`||` short-circuit at run time
  now, in all three engines - see *Short-circuit* under the eval section. An
  UNDEFINED NAME there is nonetheless a compile error since FIX-1 (#130):
  the resolver rejects it before this fold runs. Early dead-code
  elimination, which would let a name survive under a false guard, is a
  separate parked idea (#135).)
  This is what makes a feature-flag guard fold: `const DEBUG = false; if (DEBUG
  && heavy())` → `if (false)`, which the DCE then drops — matching C++ `-O3`. A
  **non-determining** leading const (`true && rest`, `false || rest`)
  contributes nothing and is dropped: if ≥2 operands remain it stays a logical
  op (`false || a || b` → `a || b`, sound for any types); if exactly ONE remains
  the result is `bool(operand)`, so the const is dropped **only when that
  operand is already bool** (`false || (x>0)` → `x>0`, via `produces_bool`: a
  comparison / `&&` / `||` / `!` / bool literal, or its M8 typed form) — `false
  || x` for a plain int `x` is left alone, since `bool(x) ≠ x`.
- performs **dead-code elimination**: an `if`/`while` whose condition folds to a
  literal has its dead branch dropped (`while (false)` removed). Crucially, a
  branch it proves dead is *eliminated, not folded* — auto-const only analyzes
  code it proves reachable (this is its DCE; eager fail-on-error in dead code is
  the *parser's* behavior for explicit `const`/literals, not auto-const's).
- **Safety (`prescan_blocked`)**: a slot is *not* promoted if the variable is
  captured by a nested function (the capture must stay an identifier), passed as
  the **first arg** of a builtin that takes it as an lvalue/identifier
  (`append`/`push`/`pop`/`insert`/`erase`/`intptr`, listed in
  `is_lvalue_arg_builtin` — a literal there throws `NotLValueEx`), used as a
  subscript/member base (`a[i]`, `a.k`), or is a `foreach`
  loop variable (implicitly reassigned each iteration despite its write count).
  Args to pure/user functions and read-only builtins are **not** blocked, so
  they fold — this is what lets pure-call folding and `isconst()` work.
- **Same early-failure rule as the parser:** a fully-constant expression in
  *reachable* code that throws when evaluated (e.g. `6/0`, a type mismatch) is
  **not** deferred to runtime — the exception propagates out of `resolve_names`
  and aborts before execution. `try/catch` does not catch it. The `runtime()`
  builtin is the documented opt-out: it is a non-const builtin, so it is not in
  the folder's const context and a call to it never folds; the containing
  expression stays a runtime computation (its *argument* is still folded, so
  `runtime(1/0)` still fails at compile time).
- **Pure-call folding.** `register_pure_funcs` first registers every
  effectively-pure NAMED function (`FuncDeclStmt::effective_pure`) into the
  folder's const `EvalContext` (`cctx`), which already holds the const builtins.
  Then a `CallExpr` with all-const arguments folds by simply `eval`-ing it
  against `cctx`: a pure func / const builtin runs and yields a literal;
  anything else (a non-pure func, `runtime()`, `print`, ...) is absent, the
  lookup throws `UndefinedVariableEx`, it's caught, and the call is left for
  runtime. This is how an auto-pure func's const-arg calls fold even though
  auto-pure is decided *after* parsing (explicit `pure` funcs already fold at
  parse time via the parser's const-eval).

Implementation notes: slots are never reused across sibling scopes
(`FuncState::next_slot` is monotonic), so the slot-keyed map can't collide.
The pass needs a *complete* tree traversal, but `for_each_child` deliberately
omits the nodes `walk()` handles itself (Block/for/foreach/try/`Expr14`), so
`prescan_blocked`, `register_pure_funcs` and the folders descend into those
explicitly.

**Pure functions: no observable side effects.** A function is pure iff it has
no side effects: it reads only consts + its params (+ calls pure functions),
nests no function, **and does not mutate a reference parameter.** The last
clause matters because mylang passes arrays/dicts **by reference**, so
`a[i] = v` / `d.k = v` / `append(a, …)` on a param *is* observable by the
caller — such a function is NOT pure (a struct is a VALUE since 2026-10-08,
so `p.f = v` on a struct param is the callee's copy - but the analysis
cannot tell `p.f` from a dict's `d.k` and still counts it, which only costs
a fold; mutating a **scalar** param is fine, it is a copy; mutating a
**fresh local** container is fine, it never escaped).
`func_mutates_input` (`resolver.cpp`) proves this with a small taint analysis:
a non-scalar param is tainted, an *identifier-lvalue* assignment from a tainted
value (`var b = a`, `var r = [a]`) taints the lhs, a `foreach` var over a
tainted container taints the var — then an element/field **write** via a tainted
base is a mutation. An element *store* `r[i] = a` does **not** taint `r` (it
writes the possibly-fresh `r`, it doesn't make `r` alias `a`) — exactly what keeps
the fresh-local builder `var r = [..]; r[i] = param` pure. Conservative
(a `clone(a)`/slice of a param taints the result, costing a pure-classification,
never soundness); the one residual gap is storing a param into a fresh empty
local then deep-mutating (`var r=[]; r[0]=a; r[0][0]=v`). A mutating function is
demoted to `effective_pure = false` for **both** auto-pure *and* an explicit
`pure func` (its `explicit_pure` — the user's word — is kept, so `ispuredecl()`
still reports it while `ispure()` does not; no error, to avoid breaking
conservative false-positives like clone-and-mutate). **Why redefining `pure`
this way costs ~no optimization:** a param-mutator can't const-fold (a const arg
is read-only → the write throws), isn't inlined (mutators are block-bodied), and
the for-range already excluded it — but it *enables* a sound pure-container-arg
for-range bound (`compute(arr)`); see the eval below.

**⛔ THE PARAMETER ESCAPE ANALYSIS (#93, `stamp_noescape_params` in
resolver.cpp) — A FALSE "SAFE" IS A USE-AFTER-FREE, SO EVERY RULE FAILS
CLOSED.** `func_mutates_input`'s transitive, escape-aware sibling: per
parameter, *can the reference this is bound to still be reachable after the
call returns?* The answer is a bit in `FuncDescriptor::noescape_params`, and
its consumer is **#94 THE BORROW BIND** — a reference argument bound with NO
retain, since the caller's slot holds one for the whole of a synchronous
call. Four rules a future editor must not soften:

- **It runs LAST in `resolve_names`, after `devirtualize_direct_calls`** — it
  reads `SymKind::global` (pass 2) and `direct_func_slot` (that call). A
  first version sat in `process_function` beside `func_mutates_input` and
  marked a global-writing function's parameter safe. The audit-table stage
  trap, with a dangling-pointer failure direction.
- **An unknown NODE SHAPE declines** (`esc_known_shape`). A node kind the
  walk does not descend into HIDES occurrences — and a hidden occurrence is
  exactly how a parameter gets wrongly marked. It is an exhaustive switch
  over the tag (no `default`), so a new kind is a build error until it is
  classified; `ForRangeStmt` (out of reach only because this pass runs
  before `specialize_types`) and `DerefExpr` are the kinds it declines.
- **An unlisted BUILTIN captures everything** (`esc_builtin_transparent`). A
  listed one claims three things at once: stores no argument, does not return
  one, and invokes no callback. **Audit the third by grep, not by eye** —
  `sum` was listed on the reasoning that a sum is a number, but `sum(arr, f)`
  is a reduce; the awk that finds every builtin reaching `VmInvoker`/
  `eval_func` is quoted at the table. A new builtin needs no entry.
  A SECOND, weaker list (`esc_builtin_no_invoke`) claims only "runs no
  MyLang code" and gates the callback rule alone. It is an allowlist of
  NON-invokers on purpose: **that grep misses `map`, `filter` and `sort`**,
  which reach their callback through a shared helper not named `builtin_*`,
  so a list built FROM the grep would have declared `sort` safe. Inverted,
  the same imprecision costs only an optimization.
- **A callee it cannot NAME poisons the whole function**, not just the
  arguments handed to it: it might reassign the global that some caller
  passed us and drop the last reference mid-call. A HIGHER-ORDER BUILTIN's
  callback is a callee like any other, and IS named when it is an inline
  lambda or a global function slot nothing reassigns (`esc_callback_fn`) —
  the fixpoint then propagates its `unsafe` along an ordinary call edge.
  One reached through a parameter or a container element still poisons.
- **`esc_collect` walks function BODIES explicitly**, because
  `for_each_child` has no `FuncDeclStmt` arm and would otherwise stop at
  the top level. That is not only an enabler for naming callbacks:
  `written_slots` — the reassigned-global-slot set that decides whether a
  call may be resolved through `slot2fn` at all — was collected from
  top-level statements ONLY, so a function body doing `helper = other;`
  was invisible and a call to `helper` elsewhere was answered for a callee
  that may no longer be there.

Every rule is pinned by a `param_escape_analysis` row that fails when the
rule is deleted (watched, one sabotage build per rule), except the
reassignment guard, which is proven REDUNDANT by an `ML_CHECK` — no test can
reach it, and the check fires if a future change ever makes it load-bearing.

**⛔ #94 THE BORROW BIND — THE CONSUMER, AND ITS THREE RUNTIME DECLINES
(2026-08-15).** With the bit set, the callee slot takes a RAW BIT-COPY of the
caller's and skips the retain at the bind AND the release at the frame pop.
The decision is ONE function, **`vm_bind_arg`** (vm.cpp), shared by the C++
`fast_bind` and the emitted push's reference arm, and the slot records the
answer in **`LValue::borrowed`** (in `is_const`'s tail padding, so the slot
did not grow — the emitter bakes a 48-byte stride). Measured on
76_funcval_dispatch: **−13.5% instructions, 0.88x wall clock**, from
1,000,000 borrows — the whole call count.

Four things a future editor must not soften, each watched failing:
- **Only a REFERENCE is ever borrowed** (`t >= t_str`). The release scan
  skips a trivial slot, so a borrowed int would keep its flag set forever and
  the next call to reuse that window slot would rebind over it. Not
  hypothetical: it fired on the first run, in ackermann, whose un-annotated
  TEMPLATE parameter is not `binds_scalar` (so the analysis claims it) but
  holds an int.
- **Never a SLICE.** A slice registers itself in its parent's live-slices set
  when COPIED, and an element write to the parent detaches every registered
  view in place (`clone_aliased_slices`), as a write through any sibling
  handle moves the whole slice (`materialize_slice`); a borrowed view is in
  no such set, so the write leaves it reading storage the detach just gave
  away — and freed, if the caller's slot held the last reference. Every
  other reference type's copy is a plain retain, which is what makes the
  bit-copy symmetric with the abandon.
- **`LValue::frame_release()` IS THE ONE RELEASE POINT.** Seven scans used to
  open-code `lv = LValue()`; a borrow makes the decision PER SLOT, and a scan
  that forgets it decrements a count the slot never took.
- **In the emitted push, the slot zeroing runs BEFORE the copy loop.** The
  qword at +40 covers `container_idx` and BOTH flag bytes, so zeroing it
  afterwards wiped the flag the reference arm had just set — a use-after-free
  from a store that reads as tidy-up.

REACH is `MYLANG_JITSTATS`' `arg_borrow` (the retain actually skipped) and
`arg_borrow_slice` (cleared by the analysis, declined by the value) — two
counters so "the tier ran" and "the tier was reachable and every value
declined" cannot be confused.

**The emitted INLINE borrow arm was BUILT AND REVERTED at the generic
push** — −3.27% Ir on bench 76 (999,999 of its calls served by generated
code) for **1.00x wall clock**, while two benches that never borrow paid
+1.44% / +0.48% Ir for the emitted bytes. The guard-elision signature
again. Full record, including the conditions under which to re-introduce
it: `plans/archived/inline-borrow-arm.md`. **One of them came true and it
is BUILT there (#97 inc 3 W5, 2026-09-21): at a FRAMELESS site the callee
is baked, so the bit is an emit-time fact and the arm is emitted only at
the sites that take it** - 76 −13.5% Ir, the whole cut being the two
helper bodies (`vm_bind_arg`, `frame_release`), while the emitted site
grew by four. The generic push keeps the helper. **Remaining cases, none
built:** the builtin-CALLBACK bind paths (`argv[i]` — sort/map/filter/
make_dict) and the tree-walker's `do_func_bind_params`.

**⛔ A REBOUND FUNCTION NAME IS A VARIABLE (#38 D, 2026-09-25).**
`func sq(x) {...}; sq = ng;` - the name is then a global holding a function
VALUE, and no pass may treat a call through it as a call to the declared
body. That was ignored in EVERY engine, `-tw -ni -nc` included, by four
passes each keyed on the declaration's name: the inferencer's template
redirect (`callee_funcinfo`), auto-purity and AutoConst's fold, the
inliner (and its recursion unroll), and the callee-set analysis (which
answered `one sq` - a wrong MUST answer the #93 escape analysis reads).
The guards: `func_name_rebound` (inferencer: a named func with any counted
write, a var-bound lambda with more than one), the resolver's
`rebound_names` (a pre-scan, by NAME, of every assignment target, because
purity is decided before the walk reaches a later reassignment) and
`global_name_rebound` (the published `global_slot_reassigned`, for
AutoConst and the Inliner). An explicit `pure func` is the exception: its
name is a compile-time binding, and rebinding it is CannotRebindConstEx in
every engine (the tree-walker used to rebind it silently).
**Two more holes in the same rule (#87, 2026-11-23):** a store into such
a name - a named function, a `var` bound to a lambda - was never checked
(`contribute` returned early for a function symbol), so `sq = 5`
compiled and `typestr(sq)` said `func(dyn)->dyn`; it now takes only a
function of a fitting signature (option B). And value instantiation
walked the ASSIGNMENT TARGET as a value use of the template: `sq = ng`
renamed the target to `sq$0`, the store wrote the instance's slot, every
guard above (all keyed by name) read `sq` as never written, and `sq(3)`
after it folded with the old body - 9 where `-nti` printed -3. A store's
target is never a value use. **And that fix alone split the name in two
(2026-11-24, CI's int job):** the store now wrote `sq`'s slot while a READ
of `sq` - `ap(sq, 3)` - was still renamed to `sq$0`, whose slot holds the
declared body, so the call printed 9 again. A template whose name is
rebound takes NO value instance (`value_instantiate_round` drops it): every
use of a variable names the one slot its stores write.

**Auto-pure & const/pure introspection.** `func_body_is_pure` (`resolver.cpp`),
run after a function body is resolved, promotes a non-pure, capture-free func to
`effective_pure` when every free identifier (`sym.kind != local`) is
`is_const` (a const global/builtin/explicit-pure func) **or the name of a
function already proven pure** (`Resolver::pure_func_names`, populated in
walk order as `process_function` decides each), it nests no function, **and it
does not mutate a reference parameter** (`func_mutates_input`, above). So a
function that calls an *earlier* auto-pure helper is itself recognized pure —
`func f(x,y)=>add(x,y)` is pure once `add` is, so `f(1,2)` const-folds (the
whole pure chain folds at compile time, like `-O3`). **A SELF-recursive function
is auto-pure** when its body is otherwise pure: `process_function` optimistically
adds the function's own name to `pure_func_names` before checking its body, so a
recursive self-call counts as a call to a pure function (sound by induction — a
recursive call to a pure function is pure), undoing the add if the body turns out
impure. This is the purity the inliner needs to CSE duplicate calls when
unrolling a recursive body (`fib(n-3)` appears twice → compute once). **But a
recursive pure func is NOT eagerly const-folded** (`func_is_self_recursive`
excludes it from AutoConst's fold context — `register_pure_funcs` + the ctor's
`prior_pure` loop): evaluating `fib(40)` at compile time would hang. A const-arg
recursion folds only through the depth/budget-bounded inliner unroll. Still
conservative: a call to a *not-yet-decided* func (forward-referenced or
**mutually**-recursive) stays impure. **Cross-input** (REPL): `resolve_names`'s
`prior_pure` arg (the persistent runtime scope) seeds both `pure_func_names`
(so a new input's `f` calling an earlier-input `add` is recognized pure) and
`AutoConst`'s fold context with the earlier inputs' effectively-pure FuncObjects
(so a call to one *folds* across inputs — `func f2()=>f(1,2)` with `f`'s
instance from an earlier input becomes `=> 5`). The same `prior_pure` scope is
also handed to the **Inliner** (`Inliner(.., prior_scope)`): its `run()`
registers earlier inputs' **effectively-pure** functions (and their
instances) into `funcs`/`spec_funcs`, so a call to a prior-input pure function
**inlines / specializes** across inputs too — `func caller(a,b)=>f(a,2*b)`
then (later) `func c2(x)=>caller(x,3)` folds `c2`'s instance body to `x + 6`,
matching what one compilation (or C++ `-O3`) produces. Cross-input is restricted
to **pure** functions on purpose: the inliner only ever CLONES a callee body, so
reusing a prior retained decl is safe, but an *impure* prior function reads/
writes mutable global state that may differ at the new site (and its result
isn't compile-time-known anyway), so it is left a runtime call. Only pure
*functions* are seeded (never a runtime var); registration skips any name the
current input defines, so a redefinition wins and a redirected call already
points at the current input's own instance - **and any name the current
input ASSIGNS** (`collect_rebound_names`, now file-scope, asked by all three
seeding sites): the name holds the prior function only until the input
rebinds it, so `gf = func(y) => y * 2; gf(3)` folded to the OLD lambda's
answer. The callee-set analysis has the same open-world rule for a rebound
NAME: a pinned symbol's points-to set is the current input's only, so a
rebound pinned name is ⊤ (it answered the declared lambda, and the
inferencer instantiated it). **A prior input's body is
POST-specialization** (it already ran `specialize_types`, so it can hold M8
`TypedScalarExpr` nodes — which the inliner never sees in a normal single
compilation, since it runs *before* `specialize_types`). So
`for_each_child`/`for_each_child_slot` (and `is_foldable_expr`) were taught the
`TypedScalarExpr` case: substitution descends into it (else a param used twice —
once outside, once inside a typed `a*2` — is only half-replaced, dangling the
inner `a`), and a const-operand one refolds to a literal (`4*2`→`8`). Without
this, `func mk(a)=>[a,a*2]` inlined cross-input crashed with "Undefined 'a'".
**AutoConst folds an
EXPRESSION-bodied function's body** (`fold_func_body` handles a bare-expr
body, not only a `{...}` block — the older `fold_function` skipped the former,
so a pure call in `func g()=>f(1,2)` never folded).
`FuncDeclStmt::{explicit_pure, effective_pure}` back the
runtime builtins `ispuredecl()`/`ispure()` (they evaluate the arg to a
`FuncObject` and read its `FuncDeclStmt`). `isconst()`/`isconstdecl()` are
resolved in the auto-const pass (`fold_isconst`): `isconstdecl` is true for
parse-time consts and `const` params; `isconst` also accepts auto-const vars and
auto-const params. All four are registered as runtime builtins (with fallback
bodies) so the names resolve even when the pass doesn't fold them.

**Function inlining & specialization** (design record:
`plans/archived/function-inlining.md`). The pieces: "inlined-at" chains
(`InlineCtx`, `errors.h`) keep backtraces identical with inlining on or off
(see *Inlined (virtual) frames* under the error model), **AST deep-clone**
(`Construct::clone()`, all node types), and the **size-only inliner**
(`Inliner` in `resolver.cpp`, run after `AutoConst`; gated by `-ni`).
It splices eligible direct calls — top-level, expression-bodied, non-capturing,
non-recursive, no nested function, arity match, body ≤ a node threshold (`-it
N`, default 24), and THE ARGUMENT RULE (below). The spliced body's params are
replaced by the INERT args (which inherit the parameter occurrence's loc), and
the body is tagged with an `InlineCtx`. **The inliner re-scans each splice**
(`walk(slot, depth+1)` after splicing), so a g-into-f-into-h chain collapses
in one pass even when declaration order defeats the bottom-up walk (h
declared before the callees it transitively reaches) or a call is newly
exposed by the re-fold — this is the "fixpoint." Two bounds keep it
finite: `MAX_INLINE_DEPTH` (16) caps nesting so
mutual recursion (`a()=>b(); b()=>a()`) terminates, and `inline_budget`
(`max(4096, 8 * program nodes)`) caps total nodes added so breadth-doubling
(`f()=>g()+g()`) can't blow the tree up; hitting either bound just leaves the
remaining calls in place (still correct — they run at runtime). A re-scanned
splice's call site already carries an `InlineCtx`, so the new frame's parent is
that existing chain (not null) and `rebase` (in `tag_inline`) re-roots the
body's own chains under it — arbitrarily deep nesting renders correctly, and a
chain mixing inlined and physical/recursive frames shows them in order. The
inlined-frame flush is keyed off
`Exception::inline_origin_emitted` (a bool), **not** the loc once-guard: the
innermost inlined node's `Construct::eval` emits its frames once and sets the
flag, so an error that arrives with a loc already set (a builtin like
`append(tbl, 9)`, a not-an-lvalue assignment `d.k = v`) still keeps its frames.
`do_func_call` sets the same flag after its own call-site flush so the enclosing
`CallExpr` doesn't re-emit, while each physical call's flush stays unconditional
(multi-level inlined call sites all show). **⛔ The flag is PER PHYSICAL
FRAME, not per exception (#38 repro B, 2026-09-25):** `Exception::push_frame`
is the ONE place every engine records a physical frame, and it resets the
flag (and the JIT's baked `jit_inline_frame`) - the exception has moved into
the CALLER, whose inlined regions are not flushed yet. It used to persist, so
a callee's virtual frame suppressed its caller's (`top -> sort -> cmpw ->
weight` lost `top`, every engine). A new frame-recording site must use
`push_frame`, never `backtrace.emplace_back`. `tag_inline` must walk a
COMPLETE child visitor (`fmi_children`): the resolver's `for_each_child`
skips Block/for/foreach/try/Expr14, which left every STATEMENT of a spliced
block body chain-less. And an inlined frame renders the callee's
`display_name` (`inline_frame_name`), exactly as a physical one does - it
rendered `weight$0` where `-ni` rendered `weight`. The oracle is
`inlined_backtrace_oracle` (`-rt`) + `tests/bt_oracle` (CLI configs):
every engine with inlining ON must render the `-ni -tw` backtrace and
caret. Backtraces are byte-identical with/without inlining, for an error in
the body AND for one evaluating an argument.

**⛔ THE ARGUMENT RULE (RULE 2, #38 follow-up, 2026-09-25) - every inlining
path (`arg_substitutable` / `arg_is_inert`, resolver.cpp).** A real call -
what `-ni` runs - evaluates every argument ONCE, left to right, BEFORE the
body, binds it (coercing a param declared `int`/`float`), and an error in
one is the CALLER's, with the argument's own caret. Pasting the argument
EXPRESSION into the body moves its evaluation to wherever the parameter is
used: after a side effect of the body (`func f(x) => tick() + x;
f(12 / z)` printed `tick` before the DivisionByZeroEx), into a guard or a
`&&` tail (the throw simply vanished when the arm was not taken), zero
times, twice, past a body that reassigns the global it reads, and under
the CALLEE's inlined-at chain (one extra virtual frame, every engine). So
an argument is substituted ONLY when it is **INERT** - it cannot throw,
has no side effect and reads nothing the body can change - AND its bind is
the identity; every other argument is bound to a frame temp at the top of
the body (`$a = arg`, "args as locals") in param order. INERT is a
fail-closed WHITELIST: a scalar literal or a deep read-only `LiteralObj`;
a caller LOCAL read; a top-level function name nothing reassigns;
`+ - *`, comparisons, `& | ^`, `&& ||`, unary `- + ! ~` over inert
operands inference proved scalar (`th` - int arithmetic wraps, float is
IEEE), and `/` `%` by a literal other than 0 and -1. NOT a runtime
divisor, NOT a shift (negative count), NOT a
subscript/member/call/global read/string op, and NOTHING under `-nti`. A
MUTABLE array/dict literal may be substituted only where the param is read
at most once (each evaluation is a fresh object). The expression engine,
when an arg is not substitutable - or when its body is not LOCAL-FREE any
more (an earlier block splice left slots of the callee's frame in it,
which the uid substitution cannot remap) - goes through the block
engine's `splice_block_call` (an `=> expr` body is a `{ return expr; }`
Block); in a loop condition (`no_block`) it declines instead. The temp
stores carry the CALL SITE's chain and the argument's span, and are
inserted after the body's statements are tagged (the Block keeps the call
site's chain too), so an argument error renders exactly what `-ni` does.
A coercing temp (an int/float parameter) with another temp-bound argument
after it stores its argument UNTYPED and is coerced in place (`$a = $a`)
once every argument is evaluated - a real call binds after evaluating all
of them, so `g(d, tick())` with a float `d` into `int a` must still run
`tick()` before the TypeErrorEx (it did not, inlined, until 2026-10-06).
The same property had three more homes, fixed with it: the old "cheap
arg to a PURE callee" substitution (the callee's purity says nothing about
the ARGUMENT), `collapse_locals` (a `var q = a / b; return 1;` body lost
its throw - it now requires an inert, value-stable rvalue, and
`count_slot_writes` counts destructure/foreach/catch writes too), and
`fold_int_arith` (`(k / z) * 0 -> 0` and `k/z - k/z -> 0` dropped a
DivisionByZeroEx in plain code, since the fold runs only with the inliner:
only inert terms merge or cancel). In the REPL a TEMPLATE BASE's body
takes no splice that adds frame slots (`in_repl_tmpl_base`): a later input
clones and RE-RESOLVES it, and the resolver cannot take a slot it did not
allocate. Nets: `inlined_backtrace_oracle` + `tests/backtrace/arg_*.my`,
`local_dropped.my` (the rendered backtrace), the `inline:` cases of
`opt_layer_equivalence` (which now runs `-ni` as a layer), and
`tests/functional/33_inline_arg_eval.my` (an event log - a VALUE
assertion cannot see a reorder).
After splicing, the inliner
**re-folds** (`Inliner::refold`): a `MultiOpConstruct`, subscript, slice, member
access, or const-builtin call folds to a literal when its operands are
compile-time constants — scalar/array/dict literals *and* const globals (the
top-level const array/dict decls are seeded into `cctx` by
`seed_const_globals`). A `has_slotted_local` guard keeps it from dereffing a
missing frame (it never evaluates a node referencing a runtime local), and it
skips lvalue positions (an assignment target, an lvalue builtin's first arg) so
a write target is never turned into a value. So a const arg propagates into a
*non-pure* expression function (`f(3)` with `f(x) => x*10+g` -> `30+g`;
`a[0]` -> `10`, `len(a)` -> `3`, `tbl[0]` -> the element) — the half AutoConst's
whole-call folding misses. A non-inlined call to a **block-bodied** function
with const arg(s) is instead **specialized**: the body is cloned, those params
bound, and folded with DCE via `AutoConst::fold_specialized` (which *catches*
const errors and discards, so a runtime error never becomes a compile one) then
`refold`. Both **scalar** and **deep read-only array/dict** const args seed a
specialization: a read-only array/dict is sound to substitute because it is
only ever folded in read positions - `fold_reads` never rewrites an assignment
lvalue or an lvalue builtin's first arg, and (fixed 2026-08-02)
`fold_lvalue_reads` folds only a write chain's INTERIOR reads (the indexes),
never its base spine: folding the seed into `arr[j] = n`'s base produced
`Obj([...])[j] = n`, which the tree-walker survived (same NotLValueEx as the
un-specialized call) but the NO-FAIL codegen refused with NotLoweredEx - a
compile refusal of a legal must-throw-at-runtime program. Any *mutation* of
the seed throws the same error at runtime as the un-specialized call
(`prescan_blocked` gained a
`block_subscript_bases` flag; the relaxed seed set keeps the genuinely-unsafe
blocks — capture, lvalue-builtin first arg, callee, foreach var — but lets a
subscript/member READ base fold, since the
param decl is kept so an lvalue base can't dangle). The shrink decision uses
`count_all_nodes` (a *complete* traversal, unlike `node_count`, so a fold buried
in a kept `var t = a[0]+a[1]` rvalue is visible). If it shrinks, a shared clone
`name$sN` is registered (deduped by (func, const-arg tuple) — an array/dict keyed
by its `intptr` identity in `value_repr`, so the same const object shares one
clone — inserted at the root block's front) and the call redirected; the clone
keeps the same frame (no re-resolution) and a `FuncDeclStmt::display_name` makes
backtraces show the original name, not `name$sN`. A **tail call to a block-bodied
function** (`return f(args);` where f's body always returns — its last statement
is a `ReturnStmt`) is inlined *directly* (`try_inline_tail`): f's body block
replaces the return statement, sound because f's own returns become the caller's
returns and f never falls through. f's params are substituted (so they must be
non-reassigned and value-stable — `tail_arg_ok`: a caller local or a const
literal, never a global or side-effecting expr, since the body reads the param
at its use points rather than once up front), and f's locals are
**re-resolved**: a single `splice_tail` pass decides each identifier by its
ORIGINAL slot — a slot `< nparams` is a param (substitute the arg), a slot `>=
nparams` is a local (remap by `caller_fsize - nparams` into a fresh range at the
top of the caller's frame). The caller's frame (`FuncDeclStmt::frame_size`, or
the root block's `slot_count` for "main", threaded through `walk` as `fsize`)
grows by f's local count, capped at 64 (`Frame::live` is one 64-bit word); over
that, the call is left as-is. The spliced body is tagged with an `InlineCtx`
like an expression splice, so a runtime error shows f's virtual frame above the
caller's real one.

**Non-tail block-body inlining (`try_inline_block` → `InlinedCallExpr`).** A
call to a block-bodied function in ANY expression position (not just
`return f(args)`) is inlined by replacing the `CallExpr` with an
**`InlinedCallExpr`** (`syntax.h`, a `SingleChildConstruct` so every
`for_each_child` walk auto-descends into its body): the callee's cloned,
param-substituted body. `InlinedCallExpr::do_eval` runs that body behind its OWN
return boundary — it points `ctx->flow` at a stack-local `FlowState` for the
body's duration and restores it (so `flow` is no longer `const`), making the
body's `return`s yield THIS expression's value instead of returning from the
caller. No statement hoisting and no eval-order change — the node sits exactly
where the call was — and no child `EvalContext` (the body block is `scope_free`,
so it runs in place; far cheaper than the EvalContext+Frame+bind a real call
pays — ~1.4x on a call-heavy non-const loop). **Scope (`block_inlinable_decl`):**
**resolved** (params + locals slotted), non-capturing, no nested function
(`contains_func` — a COMPLETE walk; the plain `for_each_child` form missed a
closure that is a decl rvalue `var h = func[..]..`, which let an inline break the
capture), **non-recursive** (a COMPLETE `refs_uid` check), no scalar-param
reassignment (a reassigned param is a by-value copy — substituting the arg would
alias it). **Args (use count by SLOT) - THE ARGUMENT RULE above:** an INERT
arg whose bind is the identity (`arg_substitutable`) is substituted DIRECTLY;
**any other arg** (a call, a global, a subscript, a division, a value a typed
param would coerce) is bound to a fresh frame **temp once** at the top of the
body (`$a = arg`, carrying the param's `decl_type` so the store coerces as the
bind would) and the param reads that temp — **"args as locals"**. Evaluating
once, first, is what a real call does, so a body that mutates the passed-in
global, a multi-use side-effecting arg, or a throwing arg the body reads
conditionally all stay sound; it also lets `f(a+b)`, `f(g())`, `f(global)`
inline. The recursion unroll's self-call args (`n-1` on an int `n`) are inert,
so they stay substituted.
**⛔ A parameter the body WRITES THROUGH takes NO argument directly, not
even a NAME** (`writes_through` / `param_written_through`, resolver.cpp:
the root of an assignment target, an inc-dec operand, or an lvalue
builtin's first argument - `p[0] = v`, `p.x += v`, `append(p, v)`); it is
temp-bound, as the call binds it. Two reasons, each a RULE 2 bug before:
an inert literal put in the lvalue position is a store to a temporary (the
tree-walker raised NotLValueEx for `h([1, 2, 3])` and the VM refused to
compile it, NotLoweredEx, while `-ni` ran it); and a NAME holding a SLICE
was not the parameter - the call's copy of a slice handle was its own view
(2026-10-12). Since question 3 (2026-10-18) a copy of a slice IS the same
array, so that half no longer holds and the name rule is only conservative
now (a missed paste, never a wrong answer). The same goes for a
parameter the body writes INTO THROUGH A MEMBER (`p.x = v`, `p.f[i] += v`,
`p.x++` - `param_member_written`): a struct is a value, so the parameter
is the call's own copy and the write must not reach the caller's
variable; the temp is that copy (the write makes it its own,
struct_own). The size
gate is the **cost model**: `body_weight` (a weighted
node sum, weights from `--weights`/`run_weight_bench`: a CALL is ~21x an arith
op, assign 11, if 7, return 3) must be **below `CALL_WEIGHT` (21)**. **Bodies WITH
locals are handled** (v2): `splice_tail` substitutes the params (by slot) and
**remaps the locals** into a fresh range at the top of the caller's frame (which
grows by the local count, capped at 64) — the same machinery tail-inline uses;
two inlines in one expression get distinct ranges. **Block-inline is SUPPRESSED
inside a loop condition** (`walk`'s `no_block` flag, threaded into `ForStmt`/
`WhileStmt` conds): the for-range specializer (run later) caches a pure-call
bound, but only recognizes the call shape, not an opaque `InlinedCallExpr`, so
inlining a `for (i; i < f(n); i++)` bound first would turn a once-evaluated
`ForRangeStmt` into a per-iteration `ForStmt` — a regression; the call is left for
for-range (expression-body inlining is NOT suppressed there — it yields a
for-range-recognizable arithmetic expression). Bounded by `MAX_INLINE_DEPTH` +
`inline_budget`, re-scanned (depth+1) so nested calls collapse, `InlineCtx`-tagged
for backtraces. A const-arg call to such a (auto-pure) func is folded by AutoConst
*before* the inliner, so block-inline only fires on the non-const-arg calls.
Registered in `block_funcs` independently of `funcs`/`spec_funcs` (a func can be
both tail-inlined and block-inlined; walk order: expr-inline, tail-inline,
block-inline, specialize). coderender renders an `InlinedCallExpr` as its
value (a single-return body) or an `inlined <name>` marker.

**Guard bodies inline to an EXPRESSIBLE ternary, not an `InlinedCallExpr`.** An
`InlinedCallExpr(Block(... return ... return ...))` sitting in expression
position is NOT writable MyLang (a block-with-returns is not an expression) — an
optimized AST that isn't a subset of the source AST. So when the spliced body is
a **temp-free guard chain** — `{ if(c1) return a1; ...; return b; }`,
`guard_to_ternary` — it is converted to the equivalent **`TernaryExpr`**
`(c1 ? a1 : (... : b))`, real code that runs in the caller's frame like any
expression (no flow boundary, no `InlinedCallExpr`). "Temp-free" requires the
args to be DIRECT-substituted, not bound to temp statements - i.e. every arg
INERT (THE ARGUMENT RULE; it used to be "any cheap arg of a PURE callee", which
dropped a throwing `f(12 / z)` whenever its arm was not taken - the callee's
purity says nothing about the ARGUMENT). An untyped template BASE's `n - 1` is
not inert (`n` may be anything), so only the typed INSTANCES unroll to
ternaries. The recursion
unroll therefore produces **nested ternaries** (fib →
`(n-1<2 ? n-1 : fib(..)+fib(..)) + (n-2<2 ? n-2 : ..)`), and the frontier
self-calls in the ternary branches still hit the per-frame cache. **A body with
write-once LOCALS** is first run through **`collapse_locals`** (copy propagation):
a `var t = <cheap INERT expr>` whose slot is written once is substituted into
its uses and the decl dropped, so `{ var t=a*a; return t; }` collapses to
`{ return a*a; }` → a temp-free guard chain → a ternary/expression
(`uc(x)` → `x*x+1`). Sound — a write-once local with an inert rvalue whose
reads keep their values to the end of the block (`rvalue_stable_after`) is
just a name for that expression. "Side-effect-free" was NOT enough: a
throwing rvalue moved into a conditional or absent use threw conditionally
or not at all. With
this, the small bodies that used to inline as a non-expressible
`InlinedCallExpr(Block(...))` now inline as **expressible** code; the
`InlinedCallExpr` form survives only for a residual that can't collapse (a
reassigned / expensive / side-effecting local), which is almost always already
over the block-inline weight gate (so not inlined at all). For this,
`for_each_child_slot` gained `TernaryExpr` / `CoalesceExpr` cases — previously
absent, so a call inside a `? :` was never inlined or devirtualized (a latent
missed-optimization, now fixed). coderender no longer prints a per-node `inlined`
marker (a ternary is self-evidently real code; the flood made a deep unroll
unreadable) — only the `InlinedCallExpr` case emits one.

**Int-algebra fold (`fold_int_arith`, run once after the inline fixpoint).** A
bottom-up algebraic simplifier for **int-typed** (`th == i`) arithmetic chains,
in three parts: (1) **`+`/`-` constant combining** — `(n-1)-1`→`n-2`, so the
unrolled frontier reads **`fib(n-3)`/`fib(n-4)`** not `fib(((n-1)-1)-1)`;
(2) **`+`/`-` like-term collection** (`fold_addsub`) — structurally-equal
side-effect-free operands merge by net coefficient: `a+a`→`2*a`, `a-a`→`0`,
`a+b-a`→`b`, `x+1+x+2`→`2*x+3` (`expr_equal` compares ids/int-literals/arith
chains; a side-effecting operand is kept verbatim per occurrence); (3) **`*`
constant-factor combining** (`fold_mul`) — `x*2*3`→`x*6`, `x*1`→`x`, `x*0`→`0`
(the last only when the non-const factors are side-effect-free, so dropping them
is sound). **SOUND for int ONLY** — `+`/`-`/`*` are associative & commutative mod
2⁶⁴ under `-fwrapv`, so regroup/reorder/merge is exact — hence **gated on
`th == i`**: a float chain (non-associative rounding) or a string `+`
(concatenation) is never touched. `/` and `%` are excluded (truncating int
division isn't associative). A rebuilt chain's base op is `Op::invalid` (asserted
in `eval_first_rvalue`, so a structural mistake aborts rather than miscomputes).
**A rebuilt chain carries the ORIGINAL's base fields** (task #75, 2026-07-28):
fold_addsub/fold_mul/make_int_mul copy_base_fields from the node they replace -
a fresh chain with EMPTY fields lost the caret AND the inlined-at chain for
errors thrown through it, which (compounded by the TYPED eval path bypassing
Construct::eval's flush hook) made the tree-walker render NO backtrace where
the VM rendered the virtual frames. TypedScalarExpr::eval_int/eval_float now
flush their own chain on an unwinding exception (a chain-less node calls the
un-wrapped *_body directly - zero cost); pinned by the
typed_inlined_backtrace_parity test (byte-identical engines).
This is the type-narrowed realization of the long-deferred "algebraic
simplification" pass, now safe because inference proved the type. **Caveat:** an
UNTYPED template base
(`func fib(n)`) has no `th`, so its body stays literal (`fib(((n-1)-1)-1)`) — its
arithmetic CAN'T be folded soundly (a future instance might be float); a concrete
/ `int`-annotated function (or any int instance) folds. The base-case guards are
never dropped (`(n-1<2 ? ... )` stays — a flat "4 calls" is unsound for a
variable `n`).

**Recursion unroll + per-frame pure-call cache (the fib win).** A pure,
TREE-recursive function (≥2 self-calls, `func_is_cacheable_recursive`) is
admitted to `block_funcs` and **unrolled in place** ("unroll the definition"):
the walk inlines its own self-calls, to a **per-function depth**
(`rec_unroll_depth`) chosen from the COST MODEL — keep adding levels while the
projected body weight (×branching each level) fits `REC_UNROLL_BUDGET` (tuned so
fib, w0≈71/branching 2, gets 2 levels; tribonacci, w0≈97/branching 3, gets 1; a
body weight >~150 gets 0 — 2 levels of a huge body is a waste, the fib-class is
small). The runtime bound is **recursion DEPTH** (`rec_depth`, bumped around the
recursive re-scan), NOT body size: a depth cap expands EVERY self-call to the
same depth (BALANCED), while a size cap stops mid-level and leaves some
self-calls un-expanded (LOPSIDED, which dedups far worse — e.g. a 3-self-call
`tribonacci` lost its third branch under the old size cap). A LEVEL is
all-or-nothing (every self-call at it is expanded). Two more correctness points:
each self-call splices a clone of the **saved ORIGINAL body** (`rec_orig`), not
the in-place-growing body, so the unroll does not compound; and `REC_NODE_CAP` is
a high size BACKSTOP for a pathological body.
The unroll's **duplicate self-calls**
(`fib(n-1)` and `fib(n-2)`'s bodies both call `fib(n-3)`) land in ONE frame (the
`InlinedCallExpr` shares the caller frame) and **dedup at runtime via a per-frame
cache**: the
inliner sets `FuncDeclStmt::cache_results`, the devirt pass turns a call to such
a func into a **`CachedCallExpr`** (a `DirectCallExpr` subclass — a SEPARATE node
so the plain `DirectCallExpr` path pays NO per-call cache check), and
`cached_call` (eval.cpp) checks the caller `Frame`'s lazily-allocated `PureCache`
(`{func, arg values}` → result): hit → reuse, miss → call + store. **Only for
a function whose every parameter is a cache-safe key type**
(`FuncDeclStmt::args_cache_safe`, stamped by the inferencer): the key holds
the argument VALUES, compared with `==` - copy-on-write detaches an array /
dict / struct key from a later write through the caller's name, but a class
instance or a box compares by IDENTITY and stays equal to itself while its
fields change, so a cached result went stale (2026-10-08: `g(c, 5)` returned
8 before and after `c.v = 100`; `-npc` said 800). **Sound**:
lazy (only calls actually made are cached → never evaluates a call the program
wouldn't, so a recursion whose base case misses negatives — `fact(-1)` — can't
diverge), and frame-scoped (the cache dies with the frame → not global
memoization, which would be the script's job). Only a **scalar** result is cached
(a pure func may return a fresh mutable container; caching it would alias it
across callers). **The unroll only pays WITH the cache** — the per-frame dedup is
what reduces the exponential; the unroll ALONE grows the body without dedup, so
it is neutral (1 level) to harmful (deeper). So depth is tuned for the
cache-on default; **`-npc`** disables the cache (the unroll still runs) to MEASURE
its contribution. **Effect: ~14x on naive `fib(32)`** (0.01s vs 0.14s CPython;
`-npc` 0.5s, `-ni` 0.28s — i.e. cache off is *slower* than no-inline, which is
why the two ship together); more when a caller calls the same `fib(k)` repeatedly
(the cache dedups those too); broad-suite geomean a slight net win. Correct for
`fib`, `ackermann`, container-returning tree recursions. The unrolled body is
**expressible** (guard bodies → ternaries, locals copy-propagated, arithmetic
int-folded), so `:show fib$0` reads
`(n-1<2 ? n-1 : fib$0(n-2)+fib$0(n-3)) + …` — real, writable MyLang. The
base-case guards CANNOT be dropped for a variable arg (a flat "4 calls" is
unsound — `n` could be 2). The only inlining-adjacent item still **deferred** is
*general* flow-sensitive type narrowing beyond the null-narrowing the check pass
already does (the int-algebraic part is done — see `fold_int_arith`).

## Static type inference (`inferencer.cpp`)

A **whole-program, compile-time** pass (`infer_types(root)`) that gives every
variable, parameter, and function return a fixed static type and **rejects type
violations before the program runs**. Gated by `-nti` (default ON; also runs
under `-nr`, since type-checking is validation). It runs *after* parsing but
*before* `resolve_names`, on the clean tree (not the inlined one), and stores
nothing on the AST — it owns an `StaticTypeArena` (`statictype.h`) and side
tables,
so it
leaves the tree untouched for the later passes (the one exception is the
named-argument desugaring below, a deliberate lowering). Full design + the
decisions behind it: `plans/archived/type-inference.md`,
`plans/archived/type-inference-questions.md`.

- **Named-argument desugaring (`lower_named_args`).** A call may pass arguments
  by name (`f(x: 1, z: 3)`, see README *Named arguments*). The parser attaches
  the labels to `ExprList::arg_names` (a transient `vector<const UniqueId *>`,
  parallel to `elems`, empty == all positional) via `pArgList` (replacing the
  generic `pList<ExprList>` for call args). The desugaring to positional form
  (filling a skipped *interior* optional with an explicit `LiteralNone`,
  enforcing the strict ordering — a leading run of positional args, then names
  in declaration order; reordering / duplicate / unknown name / missing-required
  is a compile error) happens in **two places**, because a named call must
  const-fold *identically* to its positional twin (the syntax cannot cost an
  optimization):
  - **At parse time** (`pTryDesugarNamedCall` → `pDesugarNamedArgs`,
    `parser.cpp`): when a named call's callee is a parse-time-const `pure func`
    (its `FuncObject` is available, giving the param `Identifier`s), the parser
    desugars *before* its const-fold step, so `const C = f(x: 1, z: 5)` folds
    just like `f(1, none, 5)`. A non-pure / forward / builtin callee can't be
    resolved here, so the parser marks the call non-const and leaves the names
    for the inferencer.
  - **In the inferencer** (`lower_named_args` → `lower_call_named_args`): right
    after the structural pass and **before** the fixpoint/check, every remaining
    named call is desugared. It resolves the callee with `callee_funcinfo` (so
    names need a directly-named function — a `dyn`/func-value/builtin callee is
    the error here), then maps labels to params (by interned name) the same way.

  After both, the tree holds only positional calls, so the fixpoint, the check
  pass, `resolve_names`, the optimizers, `specialize_types`, and eval **never
  see a name** — named args have provably zero effect on them. The inferencer
  lowering is syntactic, not type-checking, so it runs even when checks are
  disabled: `-nti` no longer makes `infer_types` a full no-op — it sets
  `checks_enabled = false`, and `run()` still does the structural pass +
  lowering, then returns before the fixpoint.
  **⛔ AND IT STAMPS EVERY CALL A `dyn` CALLEE (`stamp_untyped_calls`,
  #51).** The VM codegen lowers a call only on a TYPE proof -
  `vm_direct_func` (CallV), `vm_struct_ctor_def`, or `vm_dyn_callee` (the
  generic CheckCallableV + CallValueGenericV, which dispatches on the
  RUNTIME callee) - so with no stamp at all, every user call that survived
  the inliner and the folder was a NotLoweredEx compile refusal under
  `-nti` while the tree-walker ran it. `dyn` is the honest answer with no
  types, and `try_native_value_call` admits a `DirectCallExpr` carrying
  it. **A hint the codegen requires must have an `-nti` answer too.** The
  net is `corpus_diff`'s always-on `-nti` pass (both engines untyped)
  plus a `driver_checks` case; nothing in `-rt` runs untyped.

  Both sites share **one** mapping implementation, `desugar_named_call`
  (`syntax.cpp`, declared in `syntax.h`): it takes the call plus a normalized
  `vector<ParamSpec>` (`{const UniqueId *name; bool opt;}`) and owns all the
  rules (label→position by interned name, the strict ordering, the `none`
  fill, the errors). Each caller just builds the `ParamSpec` view from its own
  param representation — the parser from a `FuncObject`'s param `Identifier`s
  (`uid`/`opt_mod`), the inferencer from its `TypeSym`s (`name`/`opt_decl`) —
  and the callee-resolution + "names need a directly-named function" decision
  stays caller-specific. So a named call is rewritten, and therefore optimized,
  byte-identically wherever it is lowered. (`intern_msg`, the stable-message
  helper the compile errors need, is likewise shared from `errors.h`.)

- **Static types** are `StaticType` (`statictype.h`), distinct from the runtime
  `Type *`:
  `None` (the only-none / not-yet-pinned unit), `Bool`, `Int`, `Float`, `Str`,
  `Array<elem>`, `Dict<k,v>`, `Func(params)->ret`, `Exception`, `Dyn` (explicit
  top), each with an `opt` (nullable) flag. The lattice ops are
  `assignable`/`join`/`unify`/`equal` with the numeric promotion chain
  **`Bool <= Int <= Float`** (`join` climbs by numeric rank: `join(bool,int)` is
  int, `join(int,float)` is float; `assignable` lets bool fit int/float;
  arithmetic over bools promotes to int — `binop_result`'s `arith_join` bumps a
  bool result to int, so `true+true` is int 2; comparisons/logical → `Bool`).
  `None`/`opt` give nullability; mixed container elements fall to `Dyn`; a
  scalar/kind conflict is an error.
- **Three passes**: (1) *structural* — build scopes, one `TypeSym` per
  declaration, resolve every `Identifier` to its `TypeSym`, one `FuncInfo` per
  function; (2) *fixpoint* — **Jacobi** iteration: each round recomputes every
  symbol/return type into `acc` (the `join` of all contributions) while reading
  the previous round's stable `type`, then commits; reading stable values makes
  rounds order-independent. **⛔ A CONFLICT IN A ROUND IS NOT YET AN ERROR
  (2026-11-07):** a `join` conflict, or a contribution that does not fit a
  declared or REPL-committed type, is RECORDED (`Inferencer::conflict`) and
  raised only if it is still there in the converged round. This said "kinds
  only climb the lattice, so a conflict is stable, raised immediately" -
  false, because a type can climb to `dyn`, where the conflict disappears
  (a dyn value coerces into a numeric local, a dyn element fits any
  `array<T>`): `func big(dyn v) { if (v < 9) return v * 2; return "s"; }`
  returns `str` after round 1, since `v * 2` waits for `v`, and `dyn` after
  round 2, so `var k = 5; k = big(x);` was refused naming `str`. A new
  error a fixpoint contribution can raise goes through `conflict` too;
  (3) *check* — with final types, validate every operator, call, assignment, and
  return, throwing on a violation.
- **Inference rules of note** (the non-obvious ones): a never-(concretely-)
  called function's parameter finalizes to `Dyn` (its body must still
  type-check), while an unconstrained *local* finalizes to `None`. Param
  nullability is *declared* (`opt`/`opt dyn`) **and enforced**: the
  mandatory-`opt` rule errors if a non-opt param can actually receive `none`
  (see below) — this holds for `dyn` params too (a nullable dyn must be
  `opt dyn`; nullability is orthogonal to dyn). Local/return nullability is
  *inferred* (`None` joined with a concrete `T` is `opt T`). **A `dyn`
  var, element or field is never none (rule 3, plans/strict-container-
  types.md, 2026-11-20):** `contribute` keeps a non-opt `dyn` symbol's
  type `dyn` and records a possibly-none value as a converged-round
  CONFLICT raised as NullabilityEx (`Conflict::null`); `static_type_
  assignable` refuses a possibly-none source into a non-opt `Dyn`
  (`check_call` therefore skips the TYPE check for a param TYPED `dyn`,
  whose none is the mandatory-opt rule's); `contribute_elem` refuses a
  `none` element into a fixed non-opt element type; the parser refuses
  `dyn x;` (no zero value); `value_fits` / `ct_fit` refuse a `none` for
  a non-opt `dyn` annotation at run time, and the JIT's inline
  `array<dyn>` store tier declines a `none` to that helper. A
  container MADE at a `dyn` place is DYNAMIC - each component `dyn` -
  and takes its nullability from its own static type
  (`Inferencer::ctype_dynamic`, choice 8 as the maintainer decided it
  2026-12-14: `var dyn d = [1, 2]` is an `array<dyn>`, `[1, none]` an
  `array<dyn?>`, an unfilled component stays unfilled, and an own type
  that is no container refuses nothing). `ctype_made` is the one test
  for "made at a `dyn` place" (the node set_array_repr_hint marked, or
  a `dyn` destination) - every creation node's stamp goes through it.
  The fully nullable `array<dyn?>` is `annot_dyn_array`, the fixed
  `array<dyn>` is `annot_array_of_dyn` (`annot_dyn_dict` /
  `annot_dict_of_dyn` their dict twins); the inline tier takes both array
  pointers, the second for a value that is not none. **Hole 1 (the
  maintainer's one-bit design, 2026-12-14): a container BUILT from a
  source seen only through `dyn` - keys, values, dict of a `dyn`, filter
  of one - is `dyn` to the compiler and takes its type from that source
  at run time** (`Construct::ct_src` -> `ArgLocs` / `BuiltinCall::ct_src`
  / MapFilterV's target2 bit 3, myv v49; `ctype_from_src`, eval.cpp):
  dynamic, nullable by the ONE bit of the source's type that says whether
  its part may hold none (filter: the source's whole type, a copy). A
  compile-time guess there claimed what the source does not promise -
  keys of a dict<dyn?, int> stamped array<dyn> entered an array<dyn>
  parameter holding a none. Such a call carries no stamped type (the
  loader and verifier refuse both); a typed place still decides, and a
  call only `dyn` reaches stays untyped. `fit_annot_of` keeps a `dyn?`
  component's `opt` (it dropped it while a `dyn` checked nothing, so
  `["a", none] + [runtime(5)]`, statically an `array<dyn?>`, was
  stamped `array<dyn>` and refused a store the compiler allowed). **Hole
  2: a value seen only through `dyn` is statically `dyn` yet may hold
  none** (`Inferencer::may_hold_none`: an element / field / dict read off
  a `dyn`, a call through one, pop/top/min/max/get!/sum of one, runtime/
  clone of such, a selection's arm). The places that STORE check it
  already (a container's own type, a field, a parameter's bind); the
  places that keep a value without looking are checked where it lands - a
  `dyn` variable (`Expr14::rv_fit`), a multi-assignment target
  (`IdList::fits`), a foreach variable over a `dyn` container or
  unpacking rows an `array<dyn>` holds (`ForeachStmt::var_fits`), and a
  function's result and a literal's
  element, where the value is WRAPPED in `CastExpr`'s check form
  (`CastExpr::fit`, `none_check`): a statement-level field would be lost
  when the AST inliner pastes a returned expression into its caller,
  while a check inside the expression survives every inlining.
  `FitSpec::Place::ret` (myv v50) names a result. `runtime(x)` returns
  `Dyn` with its argument's nullability (its documented opt-out: it
  defers to runtime). `==`/`!=` are always
  well-typed (→ int); ordering is numeric-or-string. `str + anything` → str.
  **`int OP dyn` → `dyn`** — the NATURAL result of mixing a concrete with a
  variant; it is NOT forced to the concrete type. So a FRESH `var r = 3 + d`
  (d dyn) correctly infers `dyn` → `DynRequiredEx` (must be `var dyn r`), and
  `var dyn r = 3 + d` holds the actual result (int/float/…). The accumulator
  `var s = 0; s = s + x` keeps `s` int NOT by typing `s + x` int but by the
  **dyn-into-concrete COERCION** (see the mandatory-`dyn` section): `s`'s type
  comes from its non-dyn contribution (`0`), and the `dyn` rhs is a
  runtime-checked coercion.
  Higher-order builtins (`map(func,c)`, `filter(func,c)`, `sort(c,func)`,
  `make_dict(keys,gen)`, `sum(a,key)`, `find(a,x,key)` - the last only
  since #49, and only for an ARRAY container, the one kind that calls
  its key) feed the container's element type into the
  callback's params (named **or** inline lambda; `callee_funcinfo`) — for
  `make_dict` the callback's param is the KEYS array's element type (the key),
  and the result is `dict<K, V>` (K the key type, V the callback's return), the
  dict analogue of `make_array(N,gen)` (whose callback param is the int index).
  This feeding **defers while the container type is Unknown** (never feeds `dyn`
  — a premature `dyn` param is sticky and poisons the callback's ret, leaking a
  sticky `dyn` into any accumulator of the higher-order result, e.g.
  `total += make_dict(ks,f)[k]` in a loop with an inline `f`); `make_array` is
  immune since it feeds `int` unconditionally. A `var f = <lambda>` binds `f`'s
  `TypeSym` to the lambda's `FuncInfo`, so calls to `f` type its params and
  check arity.
- **New surface syntax**: the `opt` and `dyn` keywords, usable as modifiers on a
  parameter (`func f(opt x, dyn y)`) or a var/const decl (`var dyn z = ...;`,
  `var opt w;`), and **combinable as `opt dyn`** (in that order) on either.
  `opt` = nullable (may hold `none`); `dyn` = dynamically *typed* (variant — any
  type; type ops are runtime-checked). **Nullability is orthogonal to `dyn`
  (Phase B):** a bare `dyn` is *non-null*, `opt dyn` is nullable — so the four
  combinations are `T` / `opt T` / `dyn` / `opt dyn`. Implemented as
  `Identifier::{opt_mod,dyn_mod}` (params, via `pFuncParam`) and
  `pFlags::{pInOptDecl,pInDynDecl}` (decls; both can be set, for `opt dyn`).
  In `StaticType`, `opt dyn` is `g_dyn[1]` (the opt-`Dyn` ground); `with_opt`
  carries
  the opt bit onto a `Dyn` kind, and `join` keeps it when a mix collapses to dyn
  (`dyn | none` → `opt dyn` - for an inferred `var`, which the mandatory
  dyn rule then makes the program write `var dyn?`).
- **Explicit type annotations** (`int x = 5;`, `func f(str s)`,
  `array a = [...]`): the primitive type keywords `bool`/`int`/`float`/`str`/
  `array`/`dict` may replace `var` on a decl/`for`-init or precede a parameter
  name, combinable as `[const] [opt] TYPE name`. They are **not lexer keywords**
  (they stay the builtins `int()`/`array()`/…); the parser disambiguates by
  one-token lookahead — a type name is a type only when the next token (after an
  optional `const`/`opt`) is the variable name (`pAcceptDeclPrefix` in
  `parser.cpp`, shared by `pStmt` and `for`-init; uses `TokenStream::peek`). The
  annotation rides on `Identifier::decl_type` (a `DeclType` enum, `syntax.h`),
  threaded from the prefix via `ParseContext::pending_decl_type` and **also
  propagated by the resolver from the declaration to every use** (so a
  reassignment can coerce). Semantics, in the inferencer (`TypeSym::ann`): a
  **scalar** annotation *pins* the symbol's type (`reset_round` seeds the
  declared `StaticType`, `contribute` keeps it and checks each value is
  `assignable` —
  so `int x = 3.5` / `int x = 5; x = 2.5` / a wrong-typed arg to a typed param
  are errors, while `float f = 3` widens). A **non-`opt` typed var can never be
  `none`**: `int a = none` / a later `a = none` / `Point p; p = none` are a
  `NullabilityEx`, checked in the **check pass** (`Expr14` branch, via
  `ann_scalar_static_type` + `is_optish` on the rvalue) — *not* `contribute`,
  which
  defers on `none` so a transient none during the fixpoint (an `array(N)`
  element before a write) isn't misflagged. A plain `var x` (no annotation) is
  implicitly nullable and exempt; `int? a` / `opt int a` accepts `none`.
  `array`/`dict` are **generic** (only
  the kind is checked, by `enforce_decl_types` in the strict block — element
  types stay inferred, so `array a = [1,2,3]` is still flat `array<int>`). A
  scalar error is gated by `strict_dyn` (off for the `-a`/`-dti`
  non-strict passes). **Runtime:** `coerce_to_decl_type` (`eval.cpp`) does the
  numeric widenings (float←int/bool, int←bool) so a typed-float var/param holds
  a float — at the decl/assign (`handle_single_expr14`, `op == assign`, lvalue's
  `decl_type`) and at param bind (`bind_param`). **It NARROWS NOTHING and ERRORS
  on a bad type** (a `float` into an `int` throws, never truncates — use an
  explicit `int(x)`); a statically-typed rvalue can only be widening (the check
  pass rejects a narrowing at compile time), so the throw fires ONLY for a `dyn`
  value whose *runtime* type doesn't fit (the dyn-into-concrete coercion below).
  `none` passes through (nullability is a separate `opt` check). Auto-const
  inlining
  (`resolver.cpp`) and the parser's const-scalar inlining both coerce too (their
  own `coerce_decl_scalar`/`check_coerce_const_scalar` copies, since a `const`
  scalar is inlined *before* the inferencer runs — that path also does the
  type-check the inferencer can't). An **uninitialized** typed decl
  (`int x;`) gets the type's zero value (`zero_value_literal`: 0/0.0/false/""/
  []/{}), or `none` when `opt`.
- **A user STRUCT type as an annotation** (`A obj;`, `A obj = A(10)`): a struct
  name is a type in declaration position too (`StructName name`).
  **Context-free recognition:** `pAcceptDeclPrefix` (and `pFuncParam`) decide
  `A x` is a typed declaration by SHAPE alone — a (non-keyword) `IDENT`
  followed, after an optional `?`, by another `IDENT` (the var name). An
  `IDENT IDENT` run
  is never a valid expression (MyLang has no juxtaposition), so this needs **no
  symbol-table lookup for the parse decision** — the grammar stays context-free
  (we deliberately avoid the C "typedef" hack of consulting the symbol table to
  decide decl-vs-expr). `A(...)`/`A.x`/`a = ...` don't match the shape and stay
  expressions. *Then* a SEMANTIC step resolves the type name via
  `lookup_struct_type` (an identifier bound to a `StructTypeDef*` in the const
  ctx - structs register their descriptor there at parse time, with or without
  `-nc`, which turns off folding only (#54)): a name that doesn't resolve
  to a struct type is a clear `SyntaxErrorEx` ("'foo' is not a type"), not
  a silent fall-through. **It walks the WHOLE const scope chain:**
  `EvalContext::lookup` is local, and asking the innermost scope alone made
  `P p;` in every function body and block "not a type" - unnoticed until
  2026-10-07, because no test declared a struct-typed local below the top
  level.
  **Decl-vs-ternary:** a `T ? name` run is ambiguous with a ternary
  (`flag ? a : b`), so when a `?` was seen the scanner requires the token after
  `name` to be a decl terminator (`is_decl_terminator`: `;` `=` `,` `}` EOF) —
  otherwise (`:`, `(`, an operator, …) it bails to expression parsing **before**
  `lookup_struct_type` runs, so a non-struct condition name isn't wrongly
  rejected as "not a type". A plain `T name` (no `?`) is unambiguous and skips
  the check. Rides on
  `Identifier::decl_struct` (the `StructTypeDef*`) with `decl_type ==
  DeclType::strct`, threaded via `ParseContext::pending_decl_struct`. The
  inferencer pins it exactly like a scalar annotation:
  `ann_scalar_static_type` returns
  `A.struct_ty(ann_struct, ...)` (the TypeSym gains `ann_struct`), so
  `reset_round`/`contribute` pin the var and reject a wrong struct
  (`A x = B(...)` / a later `x = B(...)` → `TypeMismatchEx`, via `struct_def`
  identity in `static_type_assignable`). **Runtime:** no coercion (a struct
  binds
  as-is). An **uninitialized** struct var **zero-initializes recursively**
  (`build_zero_struct_init`, `parser.cpp`): it desugars `A obj;` to the
  constructor call `A(<zero per field>)` - 0/0.0/false/""/[]/{} per field
  kind, `none` for an `opt` field, and a nested zero constructor for a struct
  field. Being an ordinary `CallExpr`, it constructs a fresh value each eval and
  is type-checked like a hand-written construction. (`opt A obj;` / `A? obj;` →
  `none`.) **Parameters too** (`func f(A p)`): `pFuncParam` recognizes a typed
  param the same way (by shape - a type `IDENT` before the param name; then
  `lookup_struct_type` resolves it, an unresolved name being the same "not a
  type" error), sets the param's `decl_struct`, and the inferencer copies it to
  the param `TypeSym`'s
  `ann_struct` - so the param pins to struct `A` and `check_call` rejects a
  wrong-struct argument. (No runtime coercion; a struct binds as-is.)
- **Parameterized containers `array<T>` / `dict<K, V>`** (compose recursively:
  `dict<str, array<Point>>`, `array<array<int>>`). The element/key/value type is
  a **`TypeAnnot`** (`structtype.h`): a small recursive struct
  (`kind`/`opt`/`strct`/`elem`/`key`/`val`) built by **`pTypeAnnot`**
  (`parser.cpp`), carried on `Identifier::decl_annot` (vars/params) and
  `FieldDef::annot` (struct fields), shared (immutable after parse). **Parsing
  stays context-free:** `pAcceptDeclPrefix` recognizes `array`/`dict` + `<` by
  SHAPE (then `skip_angle_balanced` peeks past the balanced `<...>` to confirm
  the var name follows); `pFuncParam` and the struct-field parser do the same.
  Nested generics' merged closing token is handled by **`pAcceptCloseAngle`**
  (the `pending_gt` counter splits a `>>`/`>>>` across levels - the C++11
  trick), so no `>>` lexer change. The inferencer's **`annot_to_static_type`**
  turns a
  `TypeAnnot` into an `StaticType`; `ann_scalar_static_type` returns it (so a
  parameterized
  container is **pinned to its full type** exactly like a scalar - `reset_round`
  seeds it, `contribute` checks each value/element is `assignable`, the non-opt
  `none` rule applies), and `field_static_type` uses `fd.annot`.
  `enforce_decl_types`
  (the generic kind-only check) skips a pinned (`ann_annot`) symbol. A wrong
  element type (`array<int> a = ["x"]`, a reassign, a struct-field arg, a
  dyn-laundered `append(a,"x")`) is a compile error. **Flat storage:** the
  existing `ArrHint` path makes a typed array flat - and an **empty** typed
  array now starts flat too (`LiteralArray::do_eval` honors
  `flat_i`/`flat_f`/`flat_b` for `elems.empty()`, matching the existing `flat_s`
  case), so `array<int> a; append(a, 5)` stays unboxed. **The explicit/
  inferred `= []` form too (2026-07-18 profile #1):** the baked empty `[]`
  is rebuilt flat at compile time (`set_array_repr_hint`, below), so
  `array<int> e = []` AND the inferred `var a = []; push(a, i)` (typed
  array<int> by the fixpoint) start flat — the whole grow-from-empty class
  ran on general 48-byte LValues before (bench 13: 3x faster fixed). Generic `array a` /
  `dict d` (no `<...>`) are unchanged (element inferred). See
  `plans/archived/typed-containers-syntax.md`.
- **Compile-time TYPE QUERIES: `type`/`decltype` (-> `Type` object),
  `typestr`/`kindstr` (-> string).** All four are non-const builtins with an
  **UNEVALUATED operand** (like C++ `decltype`/`sizeof` - the arg is never
  evaluated). `fold_type_query` (`inferencer.cpp`, run in the **check pass**
  where types are final) recognizes the call, takes the argument's STATIC type
  (`decltype` requires an identifier-in-scope, else `TypeMismatchEx`/
  `WrongArgCountEx`; the others take any expression via `type_of`), and
  **replaces `args->elems[0]`** with the folded literal: a `LiteralStr` for
  `typestr` (`static_type_to_string`) / `kindstr` (`static_type_kind_string` -
  the bare kind,
  matching runtime `TypeNames`), or a baked **const `LiteralObj` Type object**
  (`build_type_value(StaticType)`, recursive) for `type`/`decltype`. It also sets
  **`CallExpr::tq_folded`**, so the call (which now just returns `args[0]`) is
  **ELIDED by BOTH engines** — the VM at codegen (a `LoadConstV`/
  `LoadLiteralObjV` of the baked literal, no builtin call), the tree-walker in
  `CallExpr`/`DirectBuiltinCallExpr::do_eval`. The **runtime builtins run ONLY
  for a NON-folded query** (an `Unknown`-typed arg, or `-nti`, where no fold
  ran): both the tree-walker `func` AND the VM's `func_v` (a **dual-ABI**
  `make_builtin_customv` registration) always build the `Type`/string from the
  runtime VALUE (`make_runtime_type_value` - a flat Type; `reflect_typeof` for
  the strings). The `tq_folded` FLAG - not a node `dynamic_cast<Literal>` check -
  is what keeps this `-nti`-correct: a user's own `typestr("hi")` is a literal
  too, so under `-nti` it must still report `"str"`, not `"hi"` (the old
  node-check heuristic was a latent tree-walker bug, now fixed). `Type` is a
  native composite type (`native_struct_type_def`,
  recursive via `opt Type` elem/key/val) registered in `struct_by_name` and
  typed by `builtin_result`. So `type(a)?.elem?.kind` works (the `opt Type`
  elem/key/val are read with optional chaining `?.`, or narrowed with `if`);
  `typestr(x)`/`kindstr(x)` are the cheap string forms. The arg-slot
  rewrite (not a whole-node replacement) needs no slot-based inferencer walk
  (`args->elems` is a direct vector). ⛔ The replaced argument is
  RETIRED (`Inferencer::retired`, alive as long as the inferencer), NEVER
  freed: its identifiers, calls and lambdas are keys in `id_sym` /
  `func_of_decl` / the callee-set maps, and `-dti` / `-a` ITERATE
  `id_sym` - freeing it was a heap-use-after-free in both dumps
  (`driver_checks` runs them over a folded query). A pass that cuts
  a subtree out of the tree while those maps are live does the same.
  And because the check pass never reaches a retired operand, a type
  query INSIDE it is folded first, innermost first, so it applies its
  own rule (`typestr(decltype(len))` printed "Type" until 2026-11-13).
  The `?`-suffix nullability format (`static_type_to_string`) matches
  `:type` and error messages.
- **Nullable `?` suffix, `~` short form, `null` alias.** `?` is a token
  (`Op::questionmark`, `operators.h`) that is the canonical short form of `opt`:
  `int? x` ≡ `opt int x`, `var? x`, `dyn? x`, `array? a`. `pAcceptDeclPrefix` is
  a run-scanner that consumes a prefix of `{const,var,dyn,opt,?,TYPE}` ending at
  the name — `dyn` is now a standalone decl starter (`dyn z;`, not only
  `var dyn z`), and a leading `?`/`opt` alone is *not* a starter (needs
  const/var/dyn/TYPE), so `int(5)`/`x = 5` stay expressions. **Param-only short
  forms** (`pFuncParam`, rejected in body decls since they're not in
  `pAcceptDeclPrefix`): a leading **`~`** = `dyn` (reusing the otherwise-unused
  `Op::bnot` token), and a trailing **`?` on the name** = `opt` — so
  `func f(x, y?, ~z?)`. `null` is a keyword (`kw_null`) the parser treats
  identically to `none` (a `LiteralNone`). The opt flag from `?` flows through
  the existing `pInOptDecl`/`Identifier::opt_mod` path, so inference/runtime
  need no `?`-specific code.
- **Errors** are compile-time (`DECL`-style plain `Exception`s, **not**
  `RuntimeException`s, so script `try/catch` cannot catch them; `errors.h`):
  `TypeMismatchEx` (type change / bad operator / wrong arg type / not callable),
  `NullabilityEx` (`none`/`opt` used where a non-opt value is required),
  `WrongArgCountEx` (arity), `DynRequiredEx` (the mandatory-`dyn` rule below),
  `OptRequiredEx` (the mandatory-`opt` rule for params, below), `ShadowingEx`
  (a `foreach` loop var written WITHOUT `var` that would shadow an outer
  variable — `ForeachStmt::implicit_var`, checked in the inferencer's structural
  pass via `lookup` of the enclosing scope; `var` is now OPTIONAL in a `foreach`
  header and always DECLARES a fresh loop-scoped var — the old bare-name
  reuse-an-existing-var path is gone — so `idsVarDecl` is set for both forms).
  Each carries an interned custom message + a `Loc`.
  **An error about a CONTRIBUTION marks the node it names (H5,
  2026-10-06):** `contribute` / `contribute_arg` take `loc, loc_end`, and
  every caller passes the span of the node it names (the assigned
  identifier, an element/member store's base, an argument, a foreach or
  idlist target) - `contribute` used to pass `Loc()` as the end, a
  zero-width caret. The one site with no node is value-template
  instantiation's phantom signature contribution (`Loc(), Loc()`).
  A DECLARATION-site error (DynRequiredEx, OptRequiredEx, a generic
  `array`/`dict` annotation's mismatch) marks the declared name:
  `TypeSym::decl_end` beside `decl_loc` (#45 - it was the zero-width
  span `decl_loc, decl_loc`, printed "col 5:4").
  **A CAPTURE'S INNER NAME IS BOUND TO THE OUTER `TypeSym` (it shares the
  outer's static type, by design) BUT IS ITS OWN BINDING (H6):**
  `Scope::capture_names` marks those aliases and `capture_uses` records
  each identifier resolved through one - inserted OR ERASED at every
  resolution, exactly as `id_sym` is overwritten, so a reused node address
  keeps no stale entry. A const check on a target (the `++`/`--` "cannot
  ++ a const") skips them.
- **Mandatory `dyn`** (`enforce_concrete_decls`, ON by default via
  `infer_types(strict=true)`, off under `-nti`): a plain `var`/`const` must
  infer a *concrete* type; if its type is `dyn` it throws `DynRequiredEx`
  demanding an explicit `dyn`/`var dyn`. Phase A (`strict_deep=false`) flags a
  top-level `dyn` — `array<dyn>` is tolerated; Phase B (the flag) would recurse
  into containers. Skips params (a never-called func's param is legitimately
  `dyn`), foreach loop vars (type derived from the container), and func names.
  Runs **after** the check pass, so a var that is `dyn` *because of* a real type
  error surfaces that error first. See `plans/archived/type-driven-specialization.md`.
- **dyn-into-concrete COERCION** (a plain `var` accepts a `dyn` value). `int OP
  dyn` is `dyn` (above), so `var s = 0; s = s + x` (x `dyn`) contributes `dyn`
  to `s`. Rather than widen `s` to dyn (which mandatory-`dyn` would then
  reject), a `dyn` value is **assignable to a concrete NUMERIC local** — a
  runtime-checked COERCION: `s` keeps the type of its NON-dyn contributions and
  the store coerces the dyn value to it (a wrong runtime type — a float into an
  int — throws; use `int(x)` to narrow). So `var s = 0; s = s + x` keeps `s`
  int, works iff `x` is an int at runtime. Mechanism: `contribute` records a
  `dyn` contribution (`round_got_dyn`) but does NOT join it (the accumulator
  collects only non-dyn contributions); `commit_round` decides — a NUMERIC
  accumulator + a dyn contribution → keep numeric and set `coerces_dyn`
  (sticky); a non-numeric / dyn-only var → fold the dyn back in → `dyn` →
  `DynRequiredEx`. For a `coerces_dyn` var the inferencer STAMPS the decl
  `Identifier::decl_type` (i/f) — so `resolve_names` propagates it and the
  store's `coerce_to_decl_type` fires, exactly like an explicit `int s`.
  Order-independent (the numeric-vs-dyn decision is at commit, not when the dyn
  arrived). A FRESH `var r = 3 + d` (only a dyn contribution) correctly stays
  `dyn` → `DynRequiredEx`; `var dyn r = 3 + d` holds the actual result.
  (`TypeSym::{round_got_dyn,coerces_dyn,decl_id}`.)
  **A CAPTURE converts the same way (2026-11-22):** a closure stores into
  its OWN copy of a captured variable, and that copy has the variable's
  type - the inferencer carries the declaration's `decl_type` to each
  capture-list Identifier (after the stamps above), and the resolver's
  capture scope hands it to every use in the body. Without it `var n = 0;
  func [n] (dyn x) { n = n + x; ... }` given 2.5 left a float in an `int`
  slot (the JIT printed its bits as an int, `-nj` printed 1, the
  tree-walker threw at the next read) - RULE 1 and RULE 2 at once.
  `tests/functional/140_capture_decl_type.my`.
  **And so does a COMPOUND (#77, 2026-11-22):** `x OP= v` is `x = x OP
  v`, so an INT variable given a value that may be a float (a `dyn` - a
  typed float is refused at compile time) has its RESULT refused at the
  store: `compile_compound_coerced` (codegen: a boxed BinOpV into a
  temp, its caret the whole compound, then CoerceNumV) and the
  tree-walker's matching check in `handle_single_expr14`. It stored the
  float until then - for a local, a global and a capture alike. A float
  variable's compound result is a float whatever it is given. A
  compound into a DICT's `int` value (#79) is a Q2 checked store
  instead: `compound_store_checked` sets `ct_store` on its lvalue, so
  every engine checks the result against the type the dict carries
  (`ct_rmw`), as a store through `dyn` is - and so does one into an
  array element (#83) - while a struct field's store refuses a float
  itself.
  `tests/functional/141_compound_dyn_store.my`.
- **⛔ A `dyn` VALUE ENTERING A TYPED PLACE IS CHECKED AT RUN TIME, BY
  ONE FUNCTION (#49, 2026-10-12; README *A `dyn` value entering a typed
  place*).** `value_fits(v, annot, FitMisfit &)` (types/fit.cpp.h) is
  the only answer to "does this value fit that declared type"; every
  engine calls it, so the refusals and their messages agree
  (`fit_error` renders one). Its walk is bounded by the ANNOTATION, not
  the value - a struct or class is a def identity test, a flat array is
  its storage kind, a `dyn` element stops it - so it needs no cycle
  guard; a container met twice at one annotation is walked once (an
  array keyed by its WINDOW, as the cycle guard keys it: two slices of
  one storage are two values). **Whether a site checks is decided statically, by
  `fit_needed(value_type, place_type, top)`** (inferencer.cpp): at the
  top level an int / float place is the numeric coercion's job, below
  it a `dyn` or unknown element counts. The homes, one per place:
  a call's bind (`ParamDesc::fit`, gated per call by
  `CallExpr::fit_args`, which `check_args()` folds into the
  CheckNoneArgsV mask - so a fit failure is a BIND fault like the none
  one), a struct constructor's field (`BoxedCtor.fit`), an element /
  field / dict-value store and a store into a variable whose type is
  declared (`Expr14::rv_fit`, `Place::var`; a `dyn` itself as much as
  one with a `dyn` inside - #83, below), each declared target of a
  multi-assignment (`IdList::fits`, checked
  just before that target's store - the VM unpacks such a statement
  into temps, `emit_multi_via_temps`), a
  dict key (`Subscript::key_fit`) and an in-place builtin's stored
  argument
  (`ExprList::arg_fit` / `fit_of(i)`), each a `FitSpec` (structtype.h:
  the annotation, the place, its name). The tree-walker calls
  `check_fit_loc` where the store or bind happens (the append path in
  builtins/arr.cpp.h too - it evaluates its own argument); the VM emits
  **`CheckFitV`** on the value's slot (`emit_fit`, its spec in
  `Chunk::fit_specs`, `.myv` v37), whose native form is
  `jit_check_fit`, conveying and exc-stamped. **⛔ A `dyn` IS CHECKED,
  NEVER REFUSED (#83, maintainer-set 2026-11-23: "we must always check
  the type of dyn before using it with an int/float or any other fixed
  type variable").** `int v = d` / `P p = d` used to be compile errors
  (`contribute` refused a `dyn` into an annotated or a committed REPL
  symbol), and so was a COMPOUND whose result may misfit. Now a `dyn`
  into such a variable converts (int/float - its `decl_type`;
  `stamp_fixed_numeric` gives a committed REPL global's use one, since
  its declaration is in an earlier input) or is checked (`rv_fit`), and
  a compound's RESULT is checked after the operation, before the store,
  the whole compound's caret: a declared variable through
  `Expr14::res_fit` (the tree-walker's `compound_checked_store`, the
  VM's `emit_checked_compound` - MoveV + CompoundV on a COPY of the
  handle, then CheckFitV and a plain store: a BinOpV would build `a +
  v`, a new array, where `+=` grows the storage every alias shares), a
  multi-assignment target through `IdList::fits` (for a compound, the
  result's check), an element / dict value through the type its
  container carries (`compound_store_checked` sets `ct_store`), a
  struct field by its own store (`coerce_struct_field`). An array's
  `+=` checks each new element against the type the array carries
  before it adds any (`TypeArr::add`), so a refusal changes nothing.
  The VM's multi-target compound into an INT target also lowers
  through temps now (`emit_checked_compound`'s CoerceNumV) - the #77
  fix had missed it, and `a, b += d` stored a float in an int slot. A
  `dyn?` into a non-opt place stays a nullability error, and an
  INFERRED non-numeric variable given a `dyn` still widens to `dyn`
  and asks for the declaration (mandatory `dyn`).
  `tests/functional/143_dyn_checked_store.my`. **A new
  place a value can enter - a new store form, a new in-place builtin, a
  new bind path - takes a FitSpec and a check through `value_fits`**,
  or a `dyn` launders a wrong value into it. The bytecode inliner does
  not paste a body holding CheckFitV (its index names the callee's
  pool). The gap left on purpose: a container reached through a `dyn`
  NAME is not a typed place, so `var dyn d = rows; d[0] = v` is
  unchecked. **Under `-nti` the BIND and CONSTRUCTOR checks still run**
  (`ParamDesc::fit` and `FieldDef::annot` are the declaration's, an
  unstamped call keeps `fit_args`, and every `-nti` call takes the
  generic op, which always checks - the none check's rule), **while no
  store is checked** (rv_fit / key_fit / arg_fit / IdList::fits are
  inference's stamps). A functional program must exit 0 under -nti
  too, so one asserting a STORE refusal gates it on a typed run (93's
  `typed`, `typestr(runtime(0)) == "dyn"`). Net:
  `tests/functional/93_dyn_fit.my` (every place, refused and fitting,
  old value kept).
- **⛔ THE CAST, `cast<T>(x)`, IS ONE FUNCTION: `cast_value`
  (types/cast.cpp.h; plans/cast.md, README *Casts*, 2026-11-19).** The
  AST node is `CastExpr` (`ConstructType::cast`; `to` is the INTERNED,
  complete TypeAnnot - the parser refuses a bare `array` / `dict` at any
  depth), the opcode `CastV` (its type an index into
  `Chunk::cast_types`, a pool of its own because `Chunk::ctypes` admits
  container types only; `.myv` v45), the JIT helper `jit_cast` (a
  conveying status helper). Every engine converts through
  `cast_value` / `cast_value_loc`, so the conversions, the refusals and
  their messages cannot drift. Four rules a change here must keep:
  - **the result has EXACTLY type T**: `type_of` is T whatever the
    operand, a container is rebuilt in T's storage
    (`cast_arr_hint`: flat for a non-opt int / float / bool and a POD
    struct, the class references for a class, else general) and carries
    T as its `ctype`. A nested container that already carries its
    target type is SHARED (a memo per walk shares one met twice); the
    top is always new (a struct / class / box copied with `clone()`).
    `cast<dyn?>` returns the value itself;
  - **a never-possible cast is a compile error** (`check_cast` /
    `cast_possible`, inferencer.cpp): decided per COMPONENT, an unknown
    or `dyn` source - or component - decided at run time, a `none`
    component UNFILLED (an empty container casts to any container
    type), the value `none` refused unless T is `?` (or `dyn?`);
  - **a constant cast folds like a call with constant arguments**
    (`pCastExpr`: evaluated at parse time for its errors, deferred to
    #96's late fold, which keeps the node when its literal's type is
    not T's - `cast<dyn>(5)` stays a cast). AutoConst and the inliner's
    refold descend into the operand (`fold_reads` has an explicit arm:
    a promoted `n` read inside a cast was left reading a dropped
    declaration's slot, `none`) but never fold the cast itself;
  - **the operand is an expression like any other**: every walker
    classifies the node (the exhaustive switches; `esc_known_shape`
    DECLINES it, since `cast<dyn?>(p)` IS `p`; the callee-set analysis
    passes the operand's set through).
  `dynarray()` is gone: `cast<array<dyn>>(a)` / `cast<array<dyn?>>(a)`
  replace it. A test that needs a GENERAL-storage typed array (which
  `dynarray`'s place-typed call used to make) builds one with an inline
  `keys()` (tests/int/93, 106).
- **AN ASSIGNMENT'S VALUE IS THE STORED VALUE (2026-10-05).** `type_of`
  of `t = v` is v's type WIDENED to the target's numeric static type
  (`numeric_widen`: int/bool into float, bool into int), for a variable,
  an element and a field alike; its runtime half is the variable's own
  `decl_type` coercion, a dict's `rv_coerce` and, for an element or field,
  `Expr14::val_widen`, which the tree-walker applies to its result and the
  VM's value form (`try_value_store`) to its value temp. It was v's type,
  so `var z = (s.f = 3)` with a float field typed `z` int while it held
  3.0 - the tree-walker's typed `z + 1` raised TypeErrorEx, and the JIT
  would have read the float's bits as an int once the VM lowered the
  form. A `dyn` target converts nothing, statically or at run time: the
  value is the rvalue as typed, whatever the dyn container stored. A
  `dyn` RVALUE into a numeric element, field or dict value converts
  too (`assign_value_widen` stamps val_widen; the static type stays
  dyn), CHECKED in both engines - `coerce_to_decl_type` in the
  tree-walker, CoerceNumV in the VM - so a misfit is the same
  TypeErrorEx everywhere (an int stored into a float element made the
  value the int 5 while the element held 5.0). ⛔ The tree-walker
  converts the value in STATEMENT position too (it cannot tell), the
  VM only in its value form, so the conversion must never throw after
  a store succeeded: an array element and a dict value convert the dyn
  rvalue BEFORE the store (rv_coerce, checked - which also keeps a
  misfit out of a general array<float?> or a dict, RULE 1); a struct
  field refuses a misfit in the store itself.
  A MULTI-assignment has NO value (question 11, 2026-10-26): the parser
  refuses one where its value would be used - an assignment's or a
  declaration's value, a `return`, a `throw` (`pRefuseMultiAssignValue`)
  - so codegen lowers it only as a statement. It evaluated to `none`
  until then (typed as the rvalue before 2026-10-06, so `array<int> w;
  w = a, b = [5, 6]` compiled and held none). What giving it a value
  would take is plans/multi-assign-value.md.
- **A MULTI-ASSIGNMENT'S TARGETS ARE WRITES LIKE ANY OTHER (2026-10-06).**
  `for_each_child` treats an IdList as a leaf, so walk_struct resolves
  each target of a non-declaring multi-assignment explicitly - until then
  they stayed out of `id_sym`, the write to each was never counted (a
  function name rebound by `q, sq = [1, seven]` kept running the declared
  body, in every engine) and spread_idlist contributed to a null symbol
  (`x, y = ["s", 2]` kept `x` typed int while it held "s"). A compound
  `a, b OP= rhs` contributes `target OP element` per target, and the check
  pass validates each such op as it validates a single compound
  (`check_compound_op`; `idlist_elem_types` is the one answer to "what
  does each target receive", shared with spread_idlist). The same
  rules as a single target now apply: an annotated `int a` refuses a dyn
  element at compile time, as `a = d` does. **An array LITERAL on the
  right is unpacked AS WRITTEN** (maintainer, 2026-10-06; README): the
  parser does not bake it (pExpr14, `in_idlist`), annotate_hints does not
  stamp its `elem_coerce` (it joins `lit_coerce_by_parent`) and its
  unpack reads untyped (`unpack_rv_th` none) - `x, y = [ri(12), 2.5]`
  gave `x` 12.0 in the tree-walker and the VM's general unpack while
  spread_idlist typed it int, and the JIT read the float as an int.
- **A JOINED parameter binds like a DECLARED one (#38 C,
  `stamp_inferred_param_types`).** (Since rule 8.2 only a lambda a
  higher-order builtin is handed still joins - every other one gets an
  instance per call site, below - and since rule 8.1 a named function's
  `opt` parameter is a template parameter.) A lambda's un-annotated param
  joins every call site's argument, so
  `f(1); f(2.5)` types it `float` - and the `int` then sat unconverted in a
  slot every typed consumer reads as a float (RULE 1: `print(f(1))` gave
  `1`). The param's `Identifier::decl_type` and its `ParamDesc::decl_type`
  are stamped i/f after the check pass, exactly like the coerces_dyn stamp
  for a local, so EVERY bind path (`bind_param`, `vm_bind_arg`, the JIT's
  bind tiers and baked-callee checks, the `.myv` image, which already
  carries ParamDesc::decl_type) coerces as for `float x`. It walks the
  LIVE tree, not `all_funcs` (which keeps FuncInfos of literals a
  parse-time bake freed), and skips a template base and an INSTANCE's
  template params (keyed by the exact argument type, they join nothing,
  and a typed param declines the frameless tiers; the bytecode inliner
  takes it, binding through CoerceNumV).
- **Mandatory `opt` for params** (`enforce_nonnull_params`, same gate/timing as
  mandatory-`dyn`): a parameter that can receive `none` from *some* call path,
  if not declared `opt`, throws `OptRequiredEx` **at the param's declaration**
  ("declare it 'opt'", or **"'opt dyn'" for a `dyn` param** — Phase B: even dyn
  params are null-checked). The check pass sets `TypeSym::received_optish` when
  a possibly-none argument reaches a non-opt param (`check_call`, where the
  nullability check now runs *before* the dyn type-escape, so it applies to dyn
  too), and this rule turns that into the declaration-site error — so
  nullability is *proven* (a non-opt param, dyn or not, is guaranteed never
  `none`, body uses it without a check), not merely checked per call site. A
  call to a function *value* (no decl to point at) still reports the old
  per-call `NullabilityEx`. The nullability analogue of mandatory-`dyn`; see
  `[[nullability-opt-roadmap]]`. **A dict read is non-`opt`:** `type_of` types
  `d[k]` / `d.k` (Subscript/MemberExpr on a `Dict`) as **`V`** (the value type):
  a missing key *throws* `KeyNotFoundEx` at runtime (or returns the default of a
  default dict), so the read is a value or an exception, never `none`. The
  explicit accessors are `get(d,k)` → `opt V` (nullable lookup) and `get!(d,k)`
  → `V` (value or throw); `dict(default_value)` → `dict<dyn, typeof default>`
  (a default dict). See the dict-access runtime notes below and
  `[[nullability-opt-roadmap]]`.
- **The defer-on-Unknown/None invariant (soundness of the fixpoint).** Any type
  computation (`binop_result`, `unary_result`, `elem_of`, `type_of` of
  Subscript/Slice/Member/CallExpr-callee, `accumulate_foreach`) that meets an
  operand the fixpoint hasn't pinned yet — `Unknown` (bottom) **or** a transient
  `None` (an `array(N)` element before a write pins it) — must return
  Unknown/defer, **never `dyn`**. A premature `dyn` is sticky (it climbs the
  lattice and never comes back) and permanently poisons a self-referential
  accumulator (`acc = (acc+i)*3`, `s += sum(a)`, a foreach loop var). The check
  pass re-validates genuine errors (`require_nonopt`, not-subscriptable) with
  the final types, so deferring during accumulate hides nothing. **When
  touching the inferencer, audit any new `return A.dyn_ty()` for this.**
  **And a CALLBACK's return is an operand too (2026-10-05):** `make_array`,
  `make_dict` and `map` built `array<f->ret>` while `f->ret` was still
  Unknown - `array<?>` is not Unknown at its top level, so it passed every
  deferral and failed a DECLARED destination's check (`array<int> a =
  make_array(n, f)` was refused; `var` waited and settled). They defer
  through `cb_ret`, as `sum`'s key form already did.
  `-dti` dumps
  every identifier's inferred type + uses to find spurious `dyn`s. The
  invariant also applies to *contributions*, not just return types:
  `accumulate_call`'s `contribute_container` (for `append`/`push`/`insert`)
  defers when the element/key type is still `Unknown` — else it would
  contribute `array<?>`, whose **outer** kind isn't `Unknown` so `contribute`'s
  own pinned-symbol guard wouldn't catch it, tripping a PINNED global array's
  cross-input assignability check before a template-instance arg settles
  (`var g=[1,2,3]; func f(x){append(g,x);} f(3)`). **That guard reaches
  inside a type now (`has_unknown`, 2026-10-07)** - a declared or pinned
  symbol's check defers on an Unknown ANYWHERE in the contribution, since
  `[p]` is `array<?>` until `p` settles and `array<P> a = [p];` was refused
  in round 1 (a valid program, with no test until then). The invariant
  also covers a **call to a TEMPLATE**: `type_of` of a `CallExpr` whose
  callee is a template
  returns `bottom` (defer), NOT the template's `ret` — a template's `ret`
  finalizes to `dyn` (it is never inferred in isolation), and instantiation is
  about to redirect this call to a concrete clone whose `ret` is the real type.
  Returning `dyn` would be sticky and survive the redirect. This is what made a
  **cross-input** `var x = fib(10)` (calling a prior-input, *pinned* template)
  reject with `DynRequiredEx` — `x` got the template's `dyn` before the redirect,
  stuck — which rolled back the instance, so a REPL template first called in a
  *later* input was left un-instantiated (unlike a script). With the defer, the
  call settles to the clone's type and the instance is retained + optimized
  exactly as in a script (`repl:` cross-input test).
- **Finalization of unconstrained symbols.** An unconstrained *param* or
  *foreach loop var* → `dyn` (could be anything); a plain local → `none`. A func
  with an Unknown *return* → `dyn` (it returns a value that depends on
  unconstrained inputs, e.g. a func only ever passed as a value); a func with no
  value-returning path → `none` (it contributed `none` to `ret_acc`). An
  unresolved identifier / callee defers to Unknown (so the enclosing var isn't
  forced to `dyn`, and the resolver's FIX-1 `UndefinedVariableEx` surfaces); a
  *builtin* used as a value is genuinely `dyn`.
  **⛔ A LOCAL THAT RECEIVED VALUES IS NOT UNCONSTRAINED (2026-10-09).** One
  whose every contribution stayed Unknown - `var y = nosuch(1)`, a copy of a
  parameter no call site feeds - finalizes `dyn`, not `none`, and is
  `untyped_dyn`: exempt from the mandatory-dyn rule (`TypeSym::got_unknown`,
  set in `contribute`). As `none` it made the inferencer, which runs before
  the resolver, refuse `y + 1` with "possibly-none (type 'none')" and hide
  the undefined name. The CHECK PASS must defer on an Unknown operand the
  same way (the arithmetic and unary checks did, the ordering comparison did
  not: "cannot compare '?'" inside a `defined()`-guarded branch, #135).
  **And a NUMERIC local that received such a value besides its typed ones
  sets `coerces_dyn`**: the value is a `dyn` at run time (the parameter
  finalizes `dyn` after the fixpoint, so the coercion rule never saw it),
  and without the store's coercion an unattributed indirect call left a
  float in an `int` slot - the JIT printed its bits, the VM aborted, the
  tree-walker threw (RULE 1 and RULE 2 at once).
- **`array(n)`'s element type is decided in its OWN function
  (`decide_array_n`, strict item 1, 2026-11-27).** `array(n)` is typed
  `array<none>` (unfilled) and filled by the variable it initializes;
  but its value could leave the function first - returned, passed, an
  element - and a CALLER's store then typed it, an `array<str>` holding
  the nones it was made with. So once the program has settled (after the
  instantiation loops), every one-argument `array(n)` whose PLACE does
  not decide it is marked by `node_id` (`arrn_dyn`), types `array<dyn?>`,
  and the fixpoint runs again. A place is the variable it is assigned to
  (its type), or a DECLARED one - a declared parameter (through a
  function value too: one every function the callee set names declares
  alike), a struct field,
  a declared container's element, an append / push / insert into one,
  through `?:` / `??` arms - which `arrn_place` hands `stamp_ctypes` as
  the `dest` to fill for (a declared place never got one, so the array
  was none-filled and the bind refused it). An inferred parameter typed
  by the callee's stores is NOT a place: the maintainer's rule is "in its
  own function". Settled, not mid-fixpoint, because "nothing decides it"
  is an answer only then. **A MIXED component is `A.mixed(a, b)`, never a bare
  `dyn_ty()`**: `dyn`, nullable when either side may be none - the
  fallback of every failed join (a literal's elements and keys, a baked
  value's, `min`/`max`, a function's returns, the lattice's own
  container join). A bare `dyn` there made the element order decide
  (`[none, 1, "s"]` was an `array<dyn>` holding a none).
- **⛔ A CONTAINER COMPONENT KEEPS ITS EXACT TYPE: two containers joined
  as the elements, keys or values of one are joined by
  `StaticTypeArena::component_join`, which makes the component `dyn`
  unless the two have the same shape (maintainer, 2026-12-04, amending
  strict choice 4).** `[[1]]` then `append(a, [2.5])` is an `array<dyn>`
  whose rows stay an `array<int>` and an `array<float>`; joining INSIDE
  them made both rows `array<float>`, changing the one already there
  (and, for a selection or a sum whose rows are not rebuilt, left an int
  row under an `array<array<float>>` type - a float store the compiler
  accepted, refused at run time). Same shape = equal at every level, a
  component still unfilled or not settled matching anything, the
  component's own `?` free (`[[1], none]` is an `array<array<int>?>`).
  Scalars still widen. EVERY element join is a component join: the
  lattice's (via `join_elem`), a literal's, a baked value's
  (`static_type_from_value`) - and the PARSER's literal widening
  never reaches inside a container element (`const_values_widen` widens
  a literal's own scalars only), or a baked `var a = [[1], [2.5]]`
  widened its row where `-nc` did not (RULE 2, watched). **And a
  container VALUE is typed by what it holds, EXACTLY**
  (`Inferencer::value_join`, #100): two different scalar kinds in one
  value are `dyn`, because a literal's scalars were widened when it was
  built, so a value that still mixes them was never built for one type
  (`values()` of a `dict<str, dyn>`, `dict(pairs)`, an `array<dyn>`
  constant). It used to join them numerically - `[1, true]` typed
  `array<int>` and adopted as flat ints, so `str()` folded printed
  `true` and `-nc` printed `1` (RULE 2), and the bake rebuilt a named
  `array<dyn>` constant's row as `[1, 1]`. A top-level join - a
  variable's values, a ternary, a return,
  `min`/`max` of values - is an ordinary `join`, whose container arm
  then joins the components this way. **And a container literal that
  flows into a joined result is built for it** (`flow_literals_into`,
  #98: a `?:` / `??` arm, a return, a variable's value, an outer place
  first), or `c ? [1] : [2.5]` held an int row typed `array<float>`.
  A nested float read over an INT row (`LoadElem2Float`'s promote arms,
  interpreted and native) is now reached only by a loaded image, whose
  proofs are input (`jit_elem2_promote_image`).
  **A refusal names the shared row, not the `dyn` its literal is
  typed:** a declared variable's literal (`accumulate_assign`) and a
  store into a declared field or element (`check_declared_store`) ask
  `check_flow_exact` FIRST - but only where `flow_kinds_fit` says every
  container literal in it meets a place of its own kind.
  `check_flow_exact` takes that as given (the check pass refused the
  other kind before it, on every older path), and run before that
  refusal it ABORTED on `array<array<int>> x = [{"a": 1}]` and on a sum
  of the other kind: the gate found it, in a REPL session.
- **Null narrowing** (`check_if`/`narrow_target`, check pass only): inside a
  proven branch a nullable var reads as non-opt — `if (x != none)` / `if (x)`
  (then), `if (x == none) ... else` (else), and the guard clause
  `if (x == none) <cannot finish>; ...` (rest of the block). Sound (the
  branch guarantees non-none). Not flow-narrowed elsewhere.
- **"Cannot finish" is ONE function, `Inferencer::always_exits`**: a
  return/throw/rethrow/break/continue, a block holding one, an if/else of
  two, a loop whose condition the PARSER found constant-true
  (`WhileStmt` / `ForStmt::cond_true`, set in both fold modes, so `-nc`
  types a function the same) with no `break` of its own (`breaks_out`),
  a `try` whose body and every catch cannot finish or whose finally
  cannot. It decides `FuncInfo::falls_through` (a reachable end returns
  `none`, so `opt` return) and the guard-clause narrowing above. It was
  return/throw, a block's LAST statement and if/else only, so a function
  returning from inside `while (true)` or from both arms of a try/catch
  was `int?` and `f() + 1` a false NullabilityEx (README *Where a
  function can end*). Answering true is a PROOF: a shape it does not
  understand answers false.
- **A container LITERAL takes a FIXED destination's type (#46,
  2026-10-08).** A FIXED symbol is one whose type is checked, never
  joined: annotated or a committed REPL global (`fixed_type`). An
  element contribution to one (a store, `append`/`push`/`insert`) is
  checked against the declared ELEMENT (`contribute_elem`) - the implied
  `array<int>` is not assignable to an `array<int?>`, arrays being
  invariant, but an element store is no alias. A container literal
  landing in a fixed place - a variable, an element, an append, an
  annotated PARAMETER (`known_params` / `arg_type`), a struct field -
  HAS that type there when it fits element by element (`literal_into`),
  and `stamp_literal_into` makes its elements widen at run time (the
  `lit_coerce_by_parent` stamp on a LiteralArray / LiteralDict; for a
  literal baked at parse time, `widen_baked_value` rewrites the
  LiteralObj once). Only a WRITTEN literal: `LiteralObj::from_literal`
  marks a bake of `[...]` / `{...}`, so a folded call or a named const
  of another element type is still refused - and only a literal whose
  every element is written too (`is_container_literal`, parser.cpp): an
  element that is a call's value or a named constant (`[f()]`, `[K]`,
  `[dict(1)]`) is checked as that value, so such a literal is not baked
  for a `var` (a const's bake is checked whole). It was baked and given
  the widening at every level, so `array<array<float>> m = [f()];`
  compiled and was refused under -nc (#74). A typed `const` container
  is widened by the PARSER when it binds it (pExpr14), because a read of
  it folded at parse time (`str(F)`) must see the run's value.
  Its STORAGE follows the destination too, at every nesting level
  (`stamp_literal_repr`): the ArrHint `array_repr_hint` derives from the
  type - the one helper `set_array_repr_hint` also uses - on each written
  literal, and `WidenShape::hint` for a value baked inside one. The
  PARSER applies the same rule to a literal a declaration annotates
  (`stamp_literal_annot`, read off the `TypeAnnot` / `dyn` - its
  `annot_arr_hint` is `array_repr_hint`'s twin), because a typed const is
  bound, and an explicit `pure` call with constant arguments RUNS, before
  inference: `pure func mk(int n) { array<dyn> a = [n]; a[0] = "s"; ...}`
  failed when folded and worked at run time. An explicit `pure` body's
  STORES get the same treatment (`pure_stamp_stores`, parser.cpp): a
  store into an element / field of a place the body declared - a
  parameter, a declared local, a struct field of one - is stamped
  rv_coerce / val_widen and its literal stamp_literal_annot'ed from the
  declarations, scoped as the language scopes them (a block, a `for`'s
  init, a foreach / catch variable); inference overwrites them later, and
  the tree-walker applies rv_coerce CHECKED (coerce_to_decl_type, the
  whole assignment's caret), as CoerceNumV does, so a stamp that meets
  a misfit (-nti) is the same error in both engines. A store into a
  DECLARED numeric variable (`float x; x = n`) gets its use's
  decl_type there too - the one resolve_names carries from the
  declaration, later. A local whose type
  only INFERENCE widens still differs there (an open design question).
  **And the parse-time BAKE follows the annotation too (2026-11-17):**
  the const evaluator builds a constant literal with no stamp by the
  JOIN of its own values (`const_values_widen`), so `array<dyn> k = [1,
  2.5, true]` was baked as 1.0, 2.5, 1.0 while -nc built 1, 2.5, true
  (RULE 2), and a const - baked in both modes - widened everywhere.
  pExpr14 now calls `stamp_literal_annot` BEFORE the bake as well, and a
  literal whose element type the annotation gives
  (`LiteralArray::annotated`, `LiteralDict::annotated`) never joins:
  elem_coerce decides. The inference twin: a literal nested in a `dyn`
  element is no longer stamped from the `dyn` (which converts nothing)
  but by annotate_hints' visit of it, at its OWN type - as a literal in
  a `dyn` variable is (tests/functional/127).
  Built from its own values, `[1.5]`
  for an `array<float?>` was flat floats and a later `none` store failed.
  **A store into a DECLARED place is checked against it (#48):**
  `declared_type_of` answers the declared type of a location - a fixed
  identifier, a struct FIELD (always declared), an element / dict value
  of a declared container - and `check_declared_store` /
  `check_builtin_store` check a field store, a nested element store and
  an append through a field or an element (`s.a = v`, `m[0][0] = v`,
  `append(s.a, v)`), which contributed to nothing and so were checked by
  nothing. A store whose container is a plain variable stays the
  contribution's to check (contribute_elem). A `dyn` value is not
  checked there (an open design question, like a dyn argument).
  A single value an in-place builtin stores (`append`/`push`/`insert`,
  insert's dict key) widens like an element store's `rv_coerce` (#47):
  `ExprList::arg_widen`, applied by the tree-walker's lvalue adapters and
  by a CoerceNumV on the argument's run slot in the VM
  (`compile_builtin_arg` - every in-place builtin path goes through it).
- **Const-container types are exact** (`static_type_from_value` recurses): a
  folded
  const array/dict is typed `array<T>`/`dict<K,V>` from its actual elements
  (heterogeneous -> `array<dyn>`). **⛔ A READ WHOSE VALUE IS FIXED HAS
  THAT VALUE'S TYPE, IN EVERY MODE (question 22, maintainer 2026-11-26)** -
  an element, member or slice of a constant at constant indexes, and a
  builtin call on constant data (no function argument, no user call
  inside: `pValueFixed`). It used to be a by-product of the FOLD - the
  literal a folded `K[0]` became was typed by its value, while `-nc`, a
  member read inside a non-constant expression (`CFG.n + r`) and a slice
  outside a const declaration were typed by the container's element type
  (RULE 2). Now the PARSER records the value on every such node it
  leaves in the tree (`Construct::fixed_val`, `pNoteFixed` - at the
  member, subscript/slice and call sites, in `pDeferFold` and in
  `nc_eval_const`) and `type_of` reads it, so folding decides nothing
  about a type. A user function's call stays typed by the program
  (decision 2: its compile-time value is right only once the program is
  typed, #96). A NEW read-shaped node kind joins `pNoteFixed`'s switch.
  Container element joins absorb `None`
  (`join_elem`) so `array(N)`-then-fill stays `array<int>`, not opt-element;
  an empty `[]` (`array<none>`) or a `dyn`-element container fits any
  `array<T>` (`static_type_elem_compat` — invariance relaxed at the bottom/top
  element). **A `none` component is UNFILLED, never "an element typed
  none" (question 9, 2026-10-25):** a read of it (`component_read`: an
  element, a key, a value, a foreach variable) is `bottom` during the
  fixpoint, so a later round's fill types it, and a reader nothing ever
  fills finalizes `dyn`; every type string spells the component `dyn`,
  and a folded `type()` / `decltype()` builds its reflection object from
  the filled type (`fill_unfilled`). So iterating an empty container is
  never a compile error, while `var a = []; append(a, 1)` stays
  `array<int>`. **So a container that HOLDS nones is never typed with an
  unfilled component** (`Inferencer::held`, 2026-11-21): `[none]`, a
  baked one, `array(n, none)`, a callback that always returns none give
  `dyn?` there - typed unfilled, `var a = [none, none]; a[0] = 5` made an
  `array<int>` holding a none (a three-engine divergence). A new site
  that builds a container's type from the types of values IN it uses
  `held()`.
  A DEFAULT dict's reads also yield its default, so its type
  joins the default's: an empty one is `dict<dyn, T>`, the type the
  unfolded `dict(v)` call has (it was `dict<none,none>`, and a folded
  `dict(0)`'s `d.a + 1` a NullabilityEx `-nc` did not raise).
- **Interaction**: const scalars are already inlined to literals before this
  pass runs, so it never sees them as symbols. A statically-known type error
  that used to surface as a runtime `TypeErrorEx`/`NotCallableEx` is now a
  compile error — to keep such an error catchable at runtime, make the value
  `dyn`. **Not yet done** (deferred): cross-statement narrowing beyond the
  patterns above.
- **FUNCTION SUBTYPING CHECKS THE SIGNATURE (option B, 2026-08-12) — and it
  is a TYPE-SOUNDNESS rule, not a style rule.** Assigning a function to a
  func-typed name requires the arity AND every *settled* param/return type to
  match; `dyn` anywhere opts that position out. It used to check **arity
  alone**, which made a function type a promise the runtime did not keep:

      func a(int k) { return k; }
      func b(int k) { return 2.5; }
      var g = a; g = b;          # was ACCEPTED
      var s = 0; s = s + g(1);   # -> s = 2.500000, though g : func(int)->int

  Every consumer of `g(1)` — the inferencer, M8, and each of the JIT's
  unboxed tiers — is entitled to treat the result as the `int` the signature
  promises, and none of them could. **This is the same principle as the
  brace-less-body note under *Invariants & hazards*: a hole in the type
  system is a hole in every unboxed tier built on it**, because they all
  elide their guards on the strength of inference's proof. Closing it here,
  once, is what lets a typed call-result tier be built with no per-call
  runtime guard.
  **TWO doors had to close, and finding only one is the trap:** an
  *annotated decl or an argument* goes through `static_type_assignable`, but
  a **REASSIGNMENT contributes through the fixpoint's `join`**, whose Func
  arm used to widen a conflicting component to `dyn` (`rj ? rj : g_dyn[0]`)
  — so tightening `assignable` alone changed nothing observable and the
  probe still ran. Both arms now consult `static_type_sig_compat`.
  **It DEFERS on an unsettled component** (Unknown / None / `dyn`), which is
  the whole reason the old code gave for staying arity-only: a callback's own
  param and return types are themselves inferred, so a strict rule would fire
  on inference ORDER rather than on a mismatch (`apply(sq, i)`, a func array,
  an inline `map` lambda — all three are pinned as ACCEPT cases). Only two
  settled concretes can refuse. `param_opt` is deliberately not compared —
  opt-ness governs call arity, which `check_call` enforces per site.
  Measured blast radius before landing: **0 of 96** corpus programs
  (bench/my + samples + tests/functional) refused.

### M8 — typed scalar specialization (`specialize_types`, the speed payoff)

After inference, `infer_types` stamps a `TypeHint` (`th`: `i`/`f`) on every node
it proved is a non-null int/float. **A `bool` node is stamped `i` too** — bool
flows through the int (`eval_int`) path, computing as `0`/`1`, which is exactly
its promoted value, so a typed scalar over bool operands is unboxed like int
(the boxing in `TypedScalarExpr::do_eval`/`LiteralBool` keeps a bool where it
must — a comparison/logical/`!` result, a bool literal — while arithmetic over
bools correctly yields int). `Construct`/`Identifier`/`Subscript`
`eval_int`/`eval_float` read a bool value/slot/element as `0`/`1` - a
GENERAL array's element too (`general_elem_int`, eval.h, which every
engine's element-int read calls, and its float twin `general_elem_float`
for a typed float chain's int or bool operand): an `array<bool>` is not
always flat (an `array<bool>` a `dyn` laundered, a constant's), and
`if (b[i])` on a general one raised TypeErrorEx in every engine until
2026-11-07 (`x * b[i]` in the tree-walker alone).
**⛔ SO `th == i` DOES NOT MEAN "int" - IT ALSO MEANS BOOL, AND A
CONSUMER THAT NEEDS THE VALUE MUST ASK (`Construct::th_bool`, added
2026-08-26).** The VM lost that distinction for four shapes:
`compile_boxed_expr` lowered a `th==i` node through the typed INT path
on the written argument that the result "is a valid int EvalValue, so a
boxed consumer reads it fine" - true for an int, FALSE for a bool. So
`a[i]`, `p.b`, `d[k]` and a slice element printed **`1`/`0`** under the
VM and the JIT where the tree-walker printed `true`/`false` - a RULE 2
divergence that shipped, while a bool VARIABLE, RETURN, `foreach`,
unpack and `dyn` read were all correct (which is exactly why nothing
noticed). `th_bool` is set wherever the inferencer stamps `th=i` for a
Bool type, and `compile_boxed_expr` falls through to the BOXED lowering
for it. **The `truthy_only` exemption is not a shortcut**: a consumer
that only asks `is_true()` cannot tell an int 0/1 from a bool, so the
four JumpUnlessTrueV feeders (if/while/for/ternary conditions) keep the
typed path - without it, `if (a[k])` stopped emitting LoadElemInt and
the E4 peephole that fuses it into `JumpUnlessElemInt`
(57_bool_reduce's whole hot loop) no longer matched. Pinned by
`tests/functional/20_bool_value_reads.my`, which asserts BOTH halves -
the value shapes render as bools, the condition/arithmetic shapes still
promote to 0/1. After
`resolve_names`, `specialize_types`
(`inferencer.cpp`, called from `mylang.cpp` + the test harness, gated by `-nti`)
rewrites hot scalar nodes — `Expr03/04` (arith), `Expr06/07` (compare),
`Expr11/12` (logical), `Expr02` (unary) — over typed operands into a single
**`TypedScalarExpr`** node (`syntax.h`). It computes via **`eval_int()` /
`eval_float()`** — typed (unboxed) eval virtuals on `Construct` (default boxes
through `eval()`/`RValue`, so a typed node may call them on any child) — with no
`num_bin_op` promotion dispatch, no PMF virtual call, and no intermediate
`EvalValue` boxing. `Identifier`/`Subscript` override `eval_int`/`eval_float`
to read a resolved-local slot / an array element's scalar directly
(`EvalValue::get_ref<T>()` avoids a refcount bump); loop/if conditions take the
unboxed path via `eval_cond` when the condition is a known int (a comparison
result is bool-typed but specialized with `result_th = i`, so conditions stay
fast). The specializer
recurses bottom-up so nested typed subtrees chain `eval_int` calls with no
boxing between them. **Effect:** ~2.8x on `bench/44_primes_sqrt`, ~2x on
float-heavy reductions; the once-slower-than-Python primes benchmark is now
faster. `th` is copied by `copy_base_fields` (clones/inliner preserve it), and
the typed eval's `get<int_type>()` throws `TypeError` if inference were ever
wrong (a safety net, not silent corruption). See `plans/archived/type-inference.md` M8.
**⛔ A FLOAT CHAIN'S INT PREFIX IS AN INT NODE (2026-10-09).** A chain
typed `f` may begin with int operands, and the operators between them
are INT operators (`i / 3 * 0.5` divides ints, `big * 4 * 0.5` wraps
first) - the float loop reads every operand as a float, so
`split_int_prefix` moves the leading int operands into their own
`Cat::arith` / `i` node, the chain's first operand. And a `kind == i`
arith/neg node asked for `eval_float` computes in int and converts the
RESULT. Both were wrong in every typed engine (RULE 2 against
`--no-opt all`); pinned by the `typed: an int operation inside a float
expression` `-rt` entry.
**A base template's body is NOT specialized** (`FuncDeclStmt::is_template`,
skipped in `specialize_types`): it is a monomorphization shell, cloned per
signature (each clone specialized separately) and run boxed for indirect
dispatch — specializing it would corrupt a different-signature clone (a float
instance's `eval_int` on a float param). `type_of` learned the `TypedScalarExpr`
case (a REPL retains a post-specialization body a later-input clone re-enters
inference on) — a defensive robustness fix (the inliner already handles
cross-input `TypedScalarExpr`).

**Loop-invariant slice hoisting (`try_hoist_loop_slices`,
inferencer.cpp; lever 3 inc 2, 2026-07-27).** A DIRECT loop-body decl
`var sl = base[a:b]` hoists ABOVE a For/While loop (a `Block{decl,
loop}` with scope_free; the decl's slot is frame-wide and resolution
already happened, so both engines just run decl-then-loop) when every
part is provably iteration-independent AND unobservable: base is an
inlined scalar LITERAL (an auto-const string) or a slotted local
NEITHER in `mut_len` NOR in `mut_content` - the content half is the
COW-DETACH hazard: an element write to a base with a LIVE slice clones
the base away (clone_aliased_slices), so a hoisted view would keep
reading the detached OLD storage while per-iteration fresh views see
the new one (pinned by the "base content write keeps per-iteration
views" test) - and the same write through ANOTHER name does the same,
so an array base also needs `FrMut::alias_content` clear (see the
for-range paragraph's aliasing rule); bounds are absent or
fr_immutable AND int-proven; and
with `Slice::base_sliceable` (a new inferencer stamp: statically
non-opt array/str) the slice CANNOT throw (pure clamping), so hoisting
is safe even for a ZERO-iteration loop. The slice var itself must be
written only by its decl (no write-through/mutating builtin - those
would COW the view privately, diverging from fresh-view-per-iteration)
and unreferenced by cond/inc. **⛔ And an ARRAY slice must not ESCAPE
(`hoist_slice_contained`, question 3):** a copy of a slice is the same
array, so one hoisted slice stored by every iteration would be ONE array
where the loop stored a fresh one each time. Its uses must be an element
read, a slice of it, `len`, or a foreach container; a STRING slice may
escape (immutable, identity unobservable). **⛔ And NOTHING it reads may
be DECLARED IN THE BODY (`licm_collect_decls`, LICM's own rule; added
2026-11-16):** `fr_collect_mutated` skips a declaration, so a body-local
`var m = [..]; var sl = m[1:3];` looked invariant and the hoisted slice
read `m` above the loop, before anything set it - TypeErrorEx in every
typed configuration where `--no-opt all` answered, shipped since the
pass was written (LICM got this check on day one; its sibling never
did, and no test sliced a body-local). A `const` declared BELOW the
slice is the same read: it binds at the body's entry (question 21). A
slice OF a hoisted slice still hoists, one visit later (`specialize()`
runs again on the wrapper block's children, and by then the first slice
is declared above the loop). Runs in
`specialize()` BEFORE try_for_range (the wrapper block's children then
specialize individually, so the loop still becomes a ForRangeStmt).
Measured with the pooled slices set (inc 1): 15_array_slice_readonly
-56% Ir / ~0.46x wall combined, 29_str -20.9% Ir; 16/47 flat.

**Loop-invariant CONTAINER-SUBSCRIPT hoisting - LICM
(`try_hoist_loop_subscripts`, inferencer.cpp, 2026-08-01).** The sibling
of the slice hoister for a nested-container READ. `for (var k = 0; k < n;
k++) s += a[i][k] * b[k][j]` re-materializes the ROW `a[i]` every
iteration - a boxed EvalValue plus an intrusive_ptr retain/release, about
half of 46_matrix_mult's inner loop - although nothing in the loop can
change it. It is hoisted into a SYNTHETIC temp (unlike the slice hoister,
which moves an existing decl, there is no decl here: `$licm<N>` gets a
fresh frame slot, so `specialize()`/`specialize_children`/`try_for_range`
now thread an `int *fsize` - the root Block's `slot_count` for main, else
`FuncDescriptor::frame_size`, exactly as the Inliner's `walk` does; null
= unresolved = no hoisting, capped at 64 slots):
`Block(scope_free){ if (0 < n) { var $licm0 = a[i]; } for (...) s +=
$licm0[k] * b[k][j]; }`.
**THE GUARD is the load-bearing part.** A slice only CLAMPS, so the slice
hoister is safe for a zero-trip loop; a SUBSCRIPT throws on OOB, and
hoisting one above a loop that runs zero times turns "never evaluated"
into "throws before the loop". The guard is the loop's own entry test
with the loop variable replaced by the init value (`COND[k := INIT]`), so
a zero-trip loop still evaluates nothing and a >=1-trip loop evaluates it
exactly once - the value iteration 1 would have read. Restricted to the
counted shape `for (var k = INIT; k CMP BOUND; ...)` with INIT and BOUND
both `fr_immutable` (hence side-effect-free), which makes the guard
literally `INIT CMP BOUND` - no substitution machinery and no risk of
duplicating a side effect into it. Two int literals decide it at compile
time: false means the body never runs (no hoist at all), true means no
guard is emitted. **The ForStmt is left UNTOUCHED and merely WRAPPED** -
try_for_range runs next and must still match the counted shape, and
losing `ForRangeStmt` would cost more than the hoist gains.
Gates on the candidate: `base_array` (not a dict/string), a CONTAINER
result (`th` neither i nor f - a scalar element is already a raw slot
read), `fr_immutable` with the loop var's uid (which also requires the
base absent from `mut_content`, so an element write anywhere in the loop
disqualifies it - that is what rules out the COW-detach hazard - and
`FrMut::alias_content` clear, since the row can be replaced through
another name, `b[i] = [..]` with `b = a`), no
reference to anything DECLARED INSIDE the body (`licm_collect_decls`:
above the loop such a slot is stale - `fr_collect_mutated` deliberately
SKIPS a pInDecl assignment, so a body-local `var m = map(..)` taints
nothing and `m[1][0]` looked invariant; the -rt suite caught exactly
this), and UNCONDITIONAL evaluation (the scan stops at the first body
statement that is not a plain expression statement, and never descends
into a ternary arm / `??` rhs / `&&`-`||` tail). Occurrences of the same
expression share one temp (`licm_expr_equal`). The result is expressible
MyLang - `:show` renders the guard and the decl as real code.
**CALLS IN THE BODY - `licm_has_opaque_call` + `CallExpr::
callable_arg_mask`.** A pure USER function is always fine (`pure` forbids
captures, global reads AND mutating a reference param, so it cannot reach
the enclosing frame at all). A CONST BUILTIN is fine too - `len(arr)`,
`abs(x)`, `str(v)` cost nothing - EXCEPT that the higher-order ones
(map/filter/sort/make_array/make_dict/find) run a CALLBACK that
`fr_collect_mutated` cannot see (it stops at a FuncDeclStmt), so a lambda
appending to the base would taint nothing and the base would look
invariant. The discriminator is a new inferencer stamp,
**`CallExpr::callable_arg_mask`** (bit i = argument i's static type is a
`Func`, or a `dyn` that might hold one) - stamped in `annotate_hints`
where types are live, because only the TYPE question is answerable there:
`effective_pure` is the RESOLVER's answer and does not exist yet. LICM
then requires each masked argument to be provably pure - an inline lambda
whose `desc->effective_pure` holds, or a name in `g_fr_pure`. Anything
else (a local variable holding a lambda, an impure named callback) is
unprovable and refuses the loop. **The mask DEFAULTS to `~0u`** so an
unstamped call - no inference ran, a node a later pass built, a field a
copy forgot - reads as "every argument may be callable" and declines.
`licm_is_const_builtin` additionally requires `sym.kind == builtin`,
since `fr_is_const_builtin` matches the NAME only and a user's own
`func len(x)` answers true there (a pre-existing looseness in
try_for_range's bound analysis, left alone).
Measured (callgrind Ir, `OPT=1 ASSERTS=0`): 46_matrix_mult whole-program
-24.1% at scale 1, and **369 -> 233 Ir per inner iteration** (the
scale-1-vs-scale-3 delta, so compile time is excluded); wall-clock
interleaved A/B **0.68x**, suite geomean cur/base 0.998x. It fires on
exactly ONE program in bench/ + samples/ (46) - a narrow blast radius by
construction, and every other program's output is byte-identical to the
pre-LICM binary.

**THE NESTED-READ FUSION - `LoadElem2Int`/`LoadElem2Float` (2026-08-01,
plans/archived/unboxing.md option A).** LICM above removes the row read
whose index is loop-INVARIANT (`a[i][k]` in the k-loop). What it cannot
touch is the
one whose outer index VARIES with the inner loop - `b[k][j]` - and that is
where 46_matrix_mult's remaining cost sat: a profile put **61% of the
inner iteration inside C++ helpers**, ~134 Ir of it in the two-op pair
`LoadElemValue t = b[k]` + `LoadElemInt dst = t[j]`. Materialising `t`
costs a helper call, an `intrusive_ptr` retain, a 32-byte `EvalValue`
copy, the `SharedArrayObjTempl` live-slices registration, and a release
when the temp is overwritten next iteration - for a row that is **alive
for exactly one instruction**. C++ gets the row with one `mov`.
The fused op BORROWS it instead: `vm_elem2_borrow_row` returns a raw
`const EvalValue &` into the outer array's storage and the scalar read
runs off that, so nothing is boxed. **The soundness argument is short,
which is the point:** the borrow is taken and consumed inside ONE
instruction (no user code, no allocation, no mutation, no unwinding can
run in between), the OUTER array holds the row's reference throughout,
the op only READS so it can trigger no copy-on-write detach, and it
creates no VIEW, so there is nothing to register in the parent's slices
set. The scalar read itself is the SHARED single-level
`vm_load_elem_int/float_core`, so the two levels cannot drift.
**The asymmetry that made this a gap rather than a design choice:** the
STORE side already did exactly this - `StoreElem2V` walks `a[i][j] = v`
in one op and `StoreElemChainV` generalises it - and the read side simply
never got the twin. It also reuses the store side's caret machinery: the
two levels need DIFFERENT carets (an OOB on `i` reports the `base[i]`
span, one on `j` the whole `base[i][j]` span) which ONE loc-table entry
per pc cannot hold, so the pair comes from `chain_locs` exactly as the
per-step store carets do. That is also what fixes the encoding: `a` is a
DUAL (outer index SLOT, chain_locs idx), `b` the inner index operand,
`target2` the base, `target` the dst - so a LITERAL outer index cannot
ride it and DECLINES to the byte-identical unfused pair, as do a
non-array level, a dict, and a `dyn` base. A deeper chain fuses its last
two levels and materialises the rest through `compile_array_base`.
The JIT emit is a plain helper call (`jit_load_elem2_int/float`): the win
is the deleted materialisation, not the call, and both indices stay
cache-aware VALUE args so a matrix loop keeps its counters pinned. It is
`op_fully_native` - the helper throws WITH the baked per-level caret
rather than loc-less, and the emit-side stamp (first conveyor wins)
supplies only the inlined-at chain. myv **v10**: the two opcodes are
APPENDED, so no ordinal moved and a v9 image would still decode - but the
version bump is what stops a v9 BINARY from mis-dispatching a v10 image.
Execution-proven by `g_jit_op_run` in the `jit_load_elem2_native` test
(the counters are bumped ONLY from emitted code; the interpreted case
goes straight to the core), plus dual-engine `elem2:` tests for values,
negative wrap at both levels, ragged rows, a slice base, both OOB carets,
and the declines. NOTE the test shape: the outer index must vary with the
INNER loop, or LICM hoists the row before codegen sees a nested read.
Measured (callgrind Ir, `OPT=1 ASSERTS=0` both sides, scale-1-vs-scale-3
delta so compile time is excluded; n=70 -> 343k inner iterations per
scale unit): 46_matrix_mult **221.5 -> 170.5 Ir per inner iteration
(-23.0%)**, whole-program -12.3% / -17.9% at scale 1 / 3; everything else
neutral (14_array_subscript +0.03%, 43_sieve +0.04%, 18_foreach_array
+0.02%, 01_while_loop +0.06%, 15_array_slice_readonly -0.55%), so the new
opcode costs no `vm_dispatch` layout tax. The suite geomean does not move
and was not expected to - the pair occurs in ONE corpus program, at three
sites, one hot. **The plan predicted ~90 Ir/iter and that was WRONG:** the
ceiling was right, the assumption that a HELPER-CALL tier would reach it
was not. The residual splits as ~87 Ir inside the helper (two levels of
`is<SharedArrayObj>` + `skind`/`size`/`offset`/`get_vec` + bounds, none of
it visible through a call boundary), ~22 in `EvalValue::operator=(&&)`
(the helper's `dst->put()` boxing an int the emit could `store_dst` in two
stores), and ~54 native.
**The INLINE tier LANDED (#93, 2026-08-02):** the two guard/read
sequences emitted at the call site (general outer -> the LValue row at
stride sizeof(LValue), bounds by an unsigned BYTE-length compare that
also catches a negative index -> non-slice flat-INT row -> the shared
count compare -> `mov rax,[rcx+r9*8]` -> the ref-aware store_dst), the
helper kept as the slow tier for every decline - slice outer/row,
non-general outer, bool/float/str/general rows, OOB (whose per-level
carets stay the helper's baked chain_locs pair). Measured: 46_matrix_mult
whole-program **-22.4%** and **170.5 -> 91.5 Ir per inner iteration** -
the ~90 the plan named as the ceiling and the helper tier missed.
Execution-proven by `g_jit_elem2_fast` (bumped by the EMITTED code; the
fusion test requires it STRICTLY, since the helper makes the values right
too). Two guards were sabotage-verified through new 5-mode `elem2:`
entries, each needing a shape-eater defeated first: SLICE rows share the
parent's SharedObject, so a raw read skipping `off` returns the PARENT's
elements (608 vs 128 - and the corpus had no slice-ROW case at all); and
BOOL rows fuse to LoadElem2Int too (a bool node is stamped `i`) but store
ONE byte per element - the catching shape needs rows >= 8 wide (a
3-element row is saved by accident: byte-length/8 rounds its count to 0
and bounds decline anyway) and must SUM the elements, not branch on them
(garbage truthiness matched an if-based version by luck).

**Counted-loop specialization (`ForRangeStmt`).** Also in `specialize_types`
(via `try_for_range`, run on the RAW `for` before its cond/inc are specialized),
the four hottest loop shapes are rewritten to a dedicated `ForRangeStmt`
(`syntax.h`): `for (var i = start; i </<= bound; i += step)` and
`for (var i = start; i >=/> bound; i -= step)` (the comparison `Op` is kept in
`cmp_op`) — matched when `i` is a resolved **int slot** (`sym.kind == local`,
`th == i`), the comparison/step directions agree (`<`/`<=` with `+`, `>=`/`>`
with `-`), and `bound`/`step` are **loop-immutable** (`fr_immutable`): a
side-effect-free **int** expr built from literals, slotted-local ids,
arith/bitwise chains, subscript/member READs, and **pure calls with immutable
args** — a **const builtin** (`len(arr)`), or an **effectively-pure USER
function** (`fr_is_pure_func`, from `g_fr_pure` — this program's
`effective_pure` funcs plus, in the REPL, prior inputs' via `prior_scope`), with
any immutable args including containers (`compute(arr)`). This is sound because
**`pure` forbids mutating a reference parameter** (see *Pure functions* below /
`func_mutates_input`): a pure call has no side effects and, given immutable
args, the same result every iteration, so it is safe to evaluate once.
Immutability is proven against two sets from `fr_collect_mutated` (which reuses
the complete `Inferencer::for_each_child` so no write is missed): **`mut_len`**
(an id whose value/length/identity may change — a direct reassign/`++`, or an
*impure* call passed the container, since a mylang array/dict/struct is a
reference an impure callee can `append`/mutate) and **`mut_content`**
(additionally an `arr[i] =`/`obj.f =` element write). A bare id / `len(arr)` arg
needs length-stability (`∉ mut_len`) — so the common fill
`for(i;i<len(a);i++) a[i]=…` still specializes (an element write doesn't change
the length); a subscript READ `arr[k]` additionally needs `∉ mut_content`. A
*pure* call taints nothing (it can't mutate its args); an *impure* call taints
the length and content of each non-scalar arg.
**⛔ THOSE SETS ARE BY NAME, AND A NAME IS NOT THE STORAGE (2026-10-08).**
Arrays and dicts are references: `b[0] = 9` changes `a[0]` when `b = a`,
and an impure function can `pop` a global a local aliases. The for-range
bound, the slice hoist and LICM each gave a different answer from
`--no-opt all` on such a loop. So `FrMut` (the sets' bundle) carries two
facts about EVERY container: `alias_content` (a store whose chain passes
through an array, a dict or a `dyn`, or a call that may run program
code) and `alias_len` (a mutating builtin on a shared container, or such
a call - an impure user function, a function value, a builtin given a
callback). A read THROUGH a shared container needs the matching flag
clear; "shared" comes from **`Construct::th_val`**, stamped in
`annotate_hints`: true for a static type that is a value ALL THE WAY DOWN
(a scalar, a string, a struct whose fields are such values) - a struct
with an array field is not, since a callee reading through it reaches
shared storage. A member store into a struct VALUE is the variable's own
copy and sets nothing. And "const builtin" does not mean "changes
nothing": `sort`/`rev_sort`/`reverse` fold on a constant and sort a
variable's array in place - `fr_builtin_mutates` names the in-place
builtins. Nets: the `alias:` cases of `opt_layer_equivalence` and the
alias rows of both hoist shape tests (watched failing with the flags
ignored). Blast radius: 1 of 194 corpus programs (a loop calling an
impure function no longer caches `len(vals)`), no bench. `ForRangeStmt::do_eval`
evaluates `bound`/`step` **once** (cached as raw `int_type`), then the
per-iteration condition test and increment are plain C on the slot's
`int_type` — no expression eval, no `num_bin_op`, no `TypedScalarExpr` dispatch
(the body still gets M8). `step` is null for the `i++`/`i--` form. The slot is
re-fetched each iteration so a body that reassigns `i` is honored;
break/continue/return go through the same `FlowState` as `ForStmt`. **Effect:**
~10% on the bench geomean (0.61x→0.55x). Cross-input guard: a prior REPL body
is post-specialization and may hold a `ForRangeStmt` whose `i_slot` the
inliner's substitution / tail re-resolution would not remap, so the inliner's
cross-input registration **skips** a prior function containing one
(`has_for_range`) — it still runs correctly as a call. coderender renders it as
the equivalent `for (...) /* counted */` so `:show`/`-a` make the optimization
visible. **Not yet specialized:** a pure-user-func bound with a *container* arg
(would need to prove the callee doesn't mutate it), and a float loop var.

### Function templates (monomorphization)

**VALUE-USED templates instantiate too (plans/value-template-
instantiation.md).** A template stored in a container/var and called
INDIRECTLY (`ops = [add_op, sub_op]; fn = ops[i%2]; fn(st, i)`) gets a
typed instance when every such call agrees on ONE settled signature.

**⛔ THE CANDIDATE SET COMES FROM THE CALLEE-SET ANALYSIS (#116
increment 3), NOT FROM THE TYPE.** It used to be a **finfo set**
stapled to the `Func` StaticType (`StaticType::finfos`, unioned by
`join`) - and that was a category error: identity metadata on a SHAPE
object, which every equality-based path in the lattice quietly
destroyed. `finfos`, `escaped_finfos`, `note_escaped_into` and
`drain_escapes` are all DELETED; `value_instantiate_round` asks
`callee_set(e)` and `callee_escaped(f)`. Blast radius of the deletion:
**0 of 126** corpus programs change `-vd` or output, and
76_funcval_dispatch still gets its `add_op$0`/`sub_op$0` instances.
See *THE CALLEE-SET ANALYSIS* below. `value_instantiate_round` (run beside
`instantiate_round`) checks per-template UNIFORMITY over the attributed
sites, makes the instance through the ordinary clone machinery
(`tmpl_cache`/`make_template_clone` - same `$N` naming/display_name),
REDIRECTS every value-use Identifier IN PLACE (uid + id_sym rebind) - the
name a DECLARATION binds is not one (`const tw = pure func..` reached only
through a baked `const OPS = [tw];` renamed its own declaration to the
instance until 2026-11-14, AlreadyDefinedEx) - and
seeds the clone's params with the signature each fixpoint round (a
phantom call - no direct call feeds them). **ESCAPES disable it**
- **ONE ESCAPE QUESTION, ONE ANSWER: `callee_escaped(f)`** - *can this
function be CALLED from a site the analysis did not see?*
`FuncInfo::value_escaped` is **DELETED** (2026-08-28). It was fed by
`escaped_finfos` (deleted in increment 3) and by a blanket rule that an
ARG-position or CAPTURE-LIST use of a template escapes it outright.
**Both of those uses are ordinary value uses now**, because the
callee-set analysis NAMES their consumers: an argument bound to a
parameter appears in `pts(param)`, so a call through that parameter is
an attributed site like any other, lands in `sites[tmpl]`, and its
signature meets the same uniformity rule as every other site.
⛔ **THAT IS WHERE `12_higher_order` WENT FROM BOXED TO TYPED.**
`func apply(f, x) => f(x);` called as `apply(sq, i)` used to escape
`sq`, so `sq` stayed a boxed template base and `f(x)` dispatched
dynamically. `sq$0` is instantiated now and
`apply$0 : func(func(int)->int, int)->int` where it was
`func(dyn,dyn)->dyn` - **-63.5% Ir per scale unit**, and it is the only
corpus program whose bytecode changes. Still declining: a BUILTIN
consumer (opaque -> `callee_escaped`), a ⊤ callee anywhere, and
attributed sites that disagree. Non-uniform
signatures across sites → no instantiation. **An UNINFORMATIVE signature
is declined too** — a `dyn` param (the clone would be just as boxed) or a
container carrying the BOTTOM `none` element type (`type_has_bottom_elem`:
`array<none>` / `dict<none,none>`, what an empty `[]`/`{}` infers and what
a container symbol KEEPS while nothing the inferencer can see writes it —
a callee filling it through its reference param contributes to the PARAM's
symbol, never back to the caller's). That case is not merely useless but
HARMFUL: the clone's params are seeded from the signature, so a body that
only READS the container types every element `none` and an ordinary use of
one (`k + ":"`) became a spurious `NullabilityEx` (until question 9 made
such a read `dyn`; the clone is still uninformative) — even though the
container is non-empty at runtime, filled by a SIBLING function
(`samples/phonebook`: `cmd_add` fills `data`, `cmd_view` iterates it; a
WRITER body repairs its param type by contribution, a reader cannot). The
decline is a DEFER, not a veto — a later fixpoint round that settles the
element type instantiates. (The DIRECT-call `instantiate_round` has the
same bottom-signature blind spot, pre-dating this feature; there a
container arg is usually written by the callee, which repairs the type.)
All value uses redirect to
ONE instance, so `ops[0] == add_op` identities hold. v1 is INPUT-LOCAL
in the REPL (a prior input's array called later keeps the base -
correct, unoptimized; pinned by a `repl:` test). This closed the last
CPython-losing bench (76_funcval_dispatch 1.05-1.12x → **0.68x**; its
callee bodies 6 boxed ops → 4 typed).

**(HISTORY: rule 8.2 replaced the join below for every lambda but one a
higher-order builtin is handed - see *Closure templates* after this
section. #115's snapshot still serves those, and its gates are what the
closure instances reuse.)**

**⛔ THE FINFO SET NOW TYPES A FACTORY-RETURNED CLOSURE'S PARAMETER
(#115, 2026-08-27) - AND THAT IS A SCRIPT-VISIBLE RULE, NOT ONLY AN
OPTIMIZATION.** `accumulate_call` fed argument types into a callee's
params only when `callee_funcinfo` could NAME it - a named function, a
func-var bound to an inline lambda, or the lambda literal itself. A
closure RETURNED from a factory is none of those:

    func make_adder(n) {
        var base = n * 10;
        return func [base] (x) { return base + x; };
    }
    var add = make_adder(i);
    add(i);                      # always an int

`x` finalized to `dyn`, so `base + x` was `int + dyn` and the whole
closure body ran boxed - the full ctx chain, a 32-byte capture read and
TWO runtime type checks per call (64 Ir against the 44 of the same
bench's counter closure, whose lambda takes no parameter and so was
never affected). The finfo set already carried the answer the whole way
- the lambda's type flows into the factory's `ret`, out of the call and
into the variable's symbol, `join` unioning the sets - so the fix is to
seed it for every function and to contribute through an INDIRECT call
whose callee type names **exactly one** candidate.

**⛔ TWO GATES, AND BOTH ARE LOAD-BEARING - EACH WAS A REFUSED-VALID-
PROGRAM BUG BEFORE IT WENT IN.**

**(a) THE DECISION IS A SNAPSHOT, TAKEN AFTER INSTANTIATION.** A finfo
set only GROWS (`join` unions it), so a callee that ends with two
candidates passes through a round holding one - and a contribution made
in that round is already committed when the second arrives. The answer
depended on ROUND ORDER, which is what the fixpoint's read-stable-values
design exists to prevent, and it is unrecoverable: nothing un-joins a
param. `snapshot_indirect_callees` decides once, from a converged state.
⛔ AND IT MUST RUN **AFTER** THE INSTANTIATE LOOP: a call to a TEMPLATE
defers by design, so a factory's return type does not exist until
instantiation has made the clone and redirected the call. Placed before
the loop the snapshot found ZERO sites and the whole rule was inert.

**(b) EVERY SITE CONTRIBUTES, AND THE JOIN DECIDES - the UNIFORMITY
rule that used to sit here is DELETED (maintainer's call, 2026-08-28),
and that is a LANGUAGE change, not a cleanup.** It said "every site
attributed to a callee must agree on the argument types, or none of
them contributes", so a factory-returned closure with disagreeing sites
declined to `dyn`.

⛔ **IT WAS NEVER COMPUTING A DIFFERENT ANSWER - IT DECIDED WHETHER TO
ANSWER AT ALL.** `contribute_arg` is the SAME function the ordinary
direct-call path uses, and a lambda the inferencer can NAME already had
every call site contribute unconditionally, the fixpoint joining them.
A factory-returned closure cannot be named, so `indirect_callee` is its
only route to `contribute_arg` - and uniformity was the gate on that
map. Same source shape, two behaviours:

```C#
var wbase = 20;                                     # B: DIRECT
var f = func [wbase] (x) { return typestr(x); };
print(f(1) + " " + f(2.5));      # float float  (join widened, int coerced)

func mk(n) { var wbase = n * 10;                    # A: FACTORY
             return func [wbase] (x) { return typestr(x); }; }
var g = mk(2);
print(g(1) + " " + g(2.5));      # WAS: dyn dyn      NOW: float float
```

and with an int/str pair, B raised `TypeMismatchEx: 'x' has type 'int'
but is assigned 'str'` while A printed happily - now both refuse. **The
two spellings of a CAPTURING closure are indistinguishable.** (A third
spelling, a NON-capturing var-bound lambda, is a TEMPLATE and
monomorphizes per signature: `f(1)` and `f("s")` both work. That is a
different feature and is untouched.)

⛔ **IT WAS SAFE TO DELETE ONLY BECAUSE THE CANDIDATE SET IS COMPLETE.**
Uniformity went in when the set UNDER-COLLECTED - `join`'s
`static_type_equal` shortcut dropped one side's members whenever two
functions shared a signature, so sites belonging to two DIFFERENT
closures were attributed to one survivor, and joining those invents a
`TypeMismatchEx` in a program with no conflict in it. The callee-set
analysis reports such a site as a TWO-candidate set, which gate (c)
below already refuses. **Do not restore this check to fix a refusal:
if a valid program is refused, the candidate set is wrong.**
Blast radius of the deletion: 1 of 123 corpus programs, one line.
Watched: restoring it fails 10 `-rt` checks and re-splits the two
adjacent lines of `25_factory_closure_param.my`.

**(c) EVERY SITE WHOSE SET *CONTAINS* THE CALLEE MUST NAME IT ALONE -
THE MULTI-SITE HOLE, which #115 SHIPPED WITH and #116 increment 2
closed (2026-08-28).** Gates (a) and (b) are both about the sites
ATTRIBUTED to a closure. Neither asks about a site that can reach it
and was *not* attributed, and a closure can be reached by both kinds
at once:

```C#
func mk_a(n) => func [n] (x) { return "A:" + typestr(x) + str(n); };
func mk_b(n) => func [n] (x) { return "B:" + typestr(x) + str(n); };
func probe(int k) {
    var only_a = mk_a(1);           # names ONE closure
    var p = [mk_a(2), mk_b(3)];     # ...the SAME FuncInfo as only_a
    var either = p[k];              # may be either
    return only_a(7) + " " + either("str");
}
print(probe(runtime(0)));
```

`only_a(7)` typed the parameter `int`; `either("str")` was never
attributed; the check pass then REFUSED the program on a signature the
rule had invented - `argument 1 has type 'str' but the parameter is
'int'`. The IDENTICAL program with no size-1 site compiles and prints
`A:dyn B:dyn`. Pinned as case (7) of
`tests/functional/25_factory_closure_param.my`, and it is what exposed
`corpus_diff`'s compile-gate gap above.

**⛔ AND THE SOURCE OF THE ANSWER IS THE CALLEE-SET ANALYSIS NOW, not
`finfos`** (#116 increment 2). `snapshot_indirect_callees` asks
`callee_set(e)` and `callee_escaped(f)`; `value_escaped` is gone from
this consumer. Measured blast radius of the migration: **0 of 126**
corpus programs change `-vd` or output - the only behaviour change is
the hole above closing. Uniformity was kept at that point as an
open language question; it has since been DELETED - see gate (b).

**⛔ AND THE SET'S INCOMPLETENESS WAS A `join` BUG - METADATA EXCLUDED
FROM EQUALITY, THEN DISCARDED BY AN EQUALITY-BASED SHORTCUT
(2026-08-28).** `join` opens with

    if (static_type_equal(a, b))
        return a;

and `finfos` is deliberately NOT part of `static_type_equal` (two
functions with one signature must stay one TYPE). So whenever two
DIFFERENT functions shared a shape - the common case - the join
returned `a` and **silently dropped b's candidates**:

    func mk_a(n) => func [n] (x) { return str(n) + str(x); };
    func mk_b(n) => func [n] (x) { return str(n) + str(x); };
    var p = [mk_a(10), mk_b(20)];   # both `func(dyn)->str`
    var f = p[k];
    f(5);          # the callee named ONE function, for a value with two

Everything asking "is this callee provably one function?" got a
confident wrong answer: #115 typed one lambda's parameter from call
sites that reach either, and `escaped_finfos` could not see it - that
ledger reports members a join DROPPED, and here they never ENTERED.
FIXED at the source: a Func whose partner adds candidates falls through
to the Func arm, which builds a fresh type and UNIONS them. **The merge
must not be done in place** - `a` is some function's own type object,
and adding to it would make that function claim a candidate it does not
have, everywhere the object is shared. Blast radius: 0 of 124 corpus
programs change compile outcome or output. Watched failing (the helper
neutered): `-rt` 1971/1972.

**THE GENERAL SHAPE, worth carrying:** when a type carries METADATA that
its equality deliberately ignores, every `if (equal) return one_of_them`
in the system is a place that metadata dies.

**⛔ AND THE REAL FIX WAS TO STOP PUTTING IT THERE.** The `join` union
above is REVERTED (#116 increment 3): `finfos` is deleted, the shortcut
is a plain `if (static_type_equal(a, b)) return a;` again, and an
`StaticType` describes SHAPE and nothing else. Patching `join` to
preserve identity was treating the symptom - the class of bug is
open-ended, because "treat equal types as interchangeable" is what a
type system is FOR. The identity question has its own answer now, keyed
by PROGRAM LOCATION.

**THE ASYMMETRY IS GONE (2026-08-28).** This used to read "the price,
stated plainly: this does NOT match the directly-bound capturing
lambda" - that form refused `f(1)` and `f("s")` while a
factory-returned closure declined to `dyn` and compiled. Deleting the
uniformity rule (gate (b)) made the two spellings identical, so the
price is no longer paid. Measured blast radius when the rule LANDED:
0 of 125 corpus programs change compile outcome, 0 of 124 change output.
Pinned by `tests/functional/25_factory_closure_param.my` and four `-rt`
entries. **Making the set COMPLETE is the real fix and is not done** -
it is an audit of finfo propagation through every flow path, which
value-template instantiation depends on too.

**⛔ A DEAD BASE TEMPLATE IS DECIDED FROM THE TREE, AND A BAKED CONST
VALUE IS NOT IN THE TREE (2026-08-25).** `is_template_base` excludes a
template NEVER used as a value from codegen - every call to it was
redirected to an instance, so the base never runs. "Used as a value" was
read off `TypeSym::value_used`, i.e. off IDENTIFIERS the inferencer can
see - and the parser's const-fold gets there FIRST: `const OPS = [sq];`
becomes ONE `LiteralObj` carrying the array, FuncObject and all, so by
inference time nothing NAMES `sq`. The base was dropped, and
`var dyn f = OPS[runtime(0)]; f(7);` reached a chunk-less body: an
ML_CHECK abort under ASSERTS, a walk of the FREED AST without them,
while `-tw` (which never tears the tree down) printed the right answer -
a RULE 2 divergence on top of the RULE 1 one. **The #149 closure now
also walks BAKED VALUES** (`keep_in_value`, inferencer.cpp): const
arrays, dicts, struct instances, a struct's folded `const` MEMBERS, and
nesting - a flat array is skipped, since it cannot hold a function and
`get_view()` would PROMOTE it. The generalisation: **when a pass asks
"is this thing referenced?", const-eval may have turned the reference
into a VALUE** - the same shape as the `abs` shadowing bug and the
brace-less-body scope bug, all three being "the parse-time evaluator
knows something the later passes cannot see". Pinned by
`tests/functional/const_pool_func.my` (watched failing: the tree-walker
printed `49 50 60 42 81`, the VM aborted).



A **named** function with ≥1 *template param* — un-annotated, non-`dyn`,
non-`opt`, or annotated with a bare `array` / `dict` (rule 5: a HOLE each
call fills; the annotation then only checks the kind, in the instance) —
is a **template** (`FuncInfo::is_template`, set in `declare_funcdecl`;
**`template_param` is the one predicate**, asked by the instantiation
rounds, the value-template rounds and the lambda marking, so a new site
must ask it too): not type-checked in isolation, but **instantiated per
call-site signature** as a typed clone the ordinary concrete-function path
handles. So `func f(x){var t=x+1; return t;}` never needs `var dyn t`, a
never-called template never errors, and `f(1); f("s")` makes two instances not a
type conflict. `dyn` is the explicit one-instance-any-type param. Full design +
deferrals: `plans/archived/function-templates.md`.

**Typed params coexist with template params** and just `join` within each
clone — the signature is keyed by the *template params only*. **An
un-annotated `opt` param IS a template param (rule 8.1)**, keyed by the
argument's type with its `?` dropped, and an omitted argument keys as
`none` (`template_arg_key`, used by both instantiation rounds - arity in
`instantiate_round` is the `[min,nparams]` range); a `none` contributed
to an `opt` param adds nothing (`contribute`), so the `none` instance's
param is an unconstrained `dyn?` and its non-none branches type-check.
⛔ A late fold refuses a call that still reaches a template BASE
(`late_fold_fits_one`): the parse's typed copy sees one call and may make
an instance where the program, seeing every call through the same value,
runs the base untyped - same type, another value (RULE 2; rule 8.1 made
this reachable through `OPS[0](3)`). **A var-bound lambda** (`var id = func(x)=>x`) becomes a template iff it
is non-capturing and the var is **write-once + calls-only** (`mark_lambda_
templates`, after the structural pass, using per-symbol `writes`/`value_used`
bookkeeping — the decl write is counted in `walk_struct`, not `declare_target`,
which runs twice via hoist); a value-used / capturing / reassigned lambda stays
join. **⛔ Its redirected calls still READ the variable (2026-11-14):** the
instance `lambda$N` is a named function bound at the top of the program, the
variable binds where it is written, so `print(f(2)); var f = func(x) => x;`
compiled and ran where `-nti` refused it (the TDZ), and a call made before
the declaration ran answered instead of raising UnboundSymbolEx. The redirect
keeps the original Identifier as the new callee's `Identifier::bind_guard`:
the resolver resolves it as an ordinary read (TDZ, the step 7 prover and the
warnings count it, and so does auto-purity), and a GLOBAL one
(`live_guard()`) is read before the call by the tree-walker (CallExpr /
DirectCallExpr / CachedCallExpr) and by codegen (`emit_bind_guard`, a
LoadGlobalV before the arguments, in both call lowerings); the AST inliner
leaves such a call a call, and the constant folders decline it because the
read fails in their const context. EACH of the inliner's four engines asks
`live_guard()` itself: the tail engine finds its call through the `return`,
and the block and specialize engines run on whatever the expression engine
left in the slot - a check in `walk()` alone let `return lf(k);` of a
block-bodied lambda, and `use(2)` once `use` was inlined, lose the read. A
local guard needs no check - a use the TDZ allows runs after the
declaration. **D4:** past `g_tmpl_max_instances`
instantiations (default 64; the
driver's `--max-instances N`, not in the README by the maintainer's choice) a
template's further calls run dynamically (`tmpl_inst_count`, a one-time stderr
warning). **⛔ A call left UNREDIRECTED runs the BASE, so the dead-base pass
must keep it (2026-11-09):** past that cap, and past the instantiation loop's
64 rounds (one per nesting level of `f([x], n - 1)`), a direct call still
names the template; the base had been dropped as dead, so the VM aborted
("call to a chunk-less function after AST teardown") where the tree-walker
answered - and an `ASSERTS=0` build, which never tears the AST down, walked
it. Every LIVE call whose callee is still a template keeps it (the same
`collect_calls` instantiate_round uses).

Mechanism (`inferencer.cpp`): the fixpoint and check pass **skip** an
un-instantiated template (`accumulate`/`accumulate_call`/`check`/`check_call`
test `is_template`); an outer loop in `infer_one`, between the main fixpoint and
finalize, runs `instantiate_round` — for each template call whose arg types have
settled, it gets-or-makes the instance for that `(template, signature)`
(`make_template_clone`: a `<name>$N` id - the user name plus a per-name
monotonic counter, so it is readable AND inspectable, `typeof(f$0)`; with
`display_name` keeping the original for backtraces -
`walk_struct`'d, `is_template=false`, inserted at the root block's front),
**redirects** the call to it, and re-runs the fixpoint; the clone's params
accumulate their one signature through the concrete path. Arity is still checked
for a template call; per-arg type/nullability is checked inside each clone.
**⛔ Only a LIVE call instantiates (2026-10-09): `instantiate_round` skips the
calls inside a template BASE's body** (`collect_calls`' `skip_templates`).
The fixpoint skips that body, so an instance such a call made was fed by no
call site and was checked with unconstrained parameters - a never-called
`func use(q) { var b = ac(2); ... }` refused `ac`'s body. Each instance of
the enclosing template is a fresh copy whose calls instantiate normally, and
a KEPT base (value-used) calls the other template's base, which #149's
closure keeps.
**⛔ A REDIRECTED CALL IS RE-KEYED EVERY ROUND (#78, 2026-11-22).** An
argument's type can widen AFTER its call was redirected - a global a later
instance assigns a float to - and the call used to stay on the instance
made for the old key, whose parameter then widened under every call that
kept that key: `f(3)` ran an instance typed float with the int 3 in it
(`-ni`'s bind converted it, so the engines disagreed). `Inferencer::
inst_of` records each instance's template and key, and `instantiate_round`
asks every call to an instance again, moving it to the instance for its
current key (a commit REPLACES each type with the round's accumulator, so
the old instance's parameter narrows back). Two rules: a key with an
unsettled part (`InstOf::open` - a closure template's withheld return,
rule 8.2) is never re-keyed, since by design two closures key alike there;
and an instance no live code reaches any more is set aside as an
un-instantiated template (`mark_orphan_instances`, each round once a call
moved - a template body does not type-check with unconstrained
parameters), then retired from the tree with its cache entry and global
binding, so `specializations()` does not list it.
`tests/functional/142_template_rekey.my`.
**A VALUE instance is re-checked too (#81, 2026-11-23):** its signature is
the agreement of the calls through the value, and `value_instantiate_round`
asks it again every round (`Inferencer::value_insts` keeps each instance's
template, signature and the uses it redirected, with their old names). A
signature that moved re-instantiates for the new one; calls that stopped
agreeing (or a value that escaped) give the uses back to the template,
whose base then runs - as it does when the calls disagree from the start -
and `value_inst_barred` keeps it there, so the rounds cannot flip. The old
instance is left with no live use and retired the #78 way (`rekeyed`). It
used to stay, its parameter joining the widened argument, so another
call's int sat unconverted in a float parameter (`str(x + 1)` printed 4
under `--no-opt all`, 4.000000 by default). Note the early return: a
round with no template value use left still re-checks the instances.
`tests/functional/145_value_template_rekey.my`.
**The `(template, signature)` cache (`tmpl_cache`) is SESSION-persistent, NOT
cleared per input** — a signature already instantiated by a prior input
**reuses** that instance instead of building a duplicate (`f(2,3)` then `f(2,3)`
again in a later input both run `f$0`, not `f$0` then `f$1`). To stay
clear of the node-identity hazard below, the cache is keyed by the stable
`template_sig_key` (the template's arena-stable `FuncInfo*` + the signature's
type strings) and **valued by the instance's interned NAME** (a `UniqueId *`,
never a node pointer); the redirect resolves that name in the global scope
(`global->syms`, whose `TypeSym`/`FuncInfo` are pinned), so a prior input's
instance is reached by name, not by a stale node. `infer_input` snapshots the
cache and restores it if the input is rejected (so a rolled-back clone leaves no
entry); the clone-name counter stays monotonic. **Subtlety:** `id_sym`/
`func_of_decl` are keyed by node POINTER and
persist for the session, so a fresh input node can reuse a freed node's address
— `walk_struct` therefore **always re-resolves** an identifier (never
`if (!id_sym.count(id))`, which would keep a stale entry and bind an input's
callee to a prior clone), and `make_template_clone` clears the clone subtree's
`id_sym`/`func_of_decl`. (This was an MSVC-only, address-dependent,
non-deterministic bug, root-caused via CI instrumentation; GCC/clang +
sanitizers never reproduced it.)

### Closure templates (rule 8.2, plans/strict-container-types.md section 10)

**A lambda's call sites do not join; each gets an INSTANCE.** Every
lambda with a template parameter (`template_param`) that is not a
write-once, calls-only template (`mark_lambda_templates`) and that no
higher-order builtin is handed (`mark_closure_templates`'s `fed` set: those
keep joining - a provisional choice, plan section 8) is a CLOSURE TEMPLATE
(`FuncInfo::closure_tmpl`). Its own body is the BASE: an ordinary checked
function no call site contributes to, so its template parameters stay
unconstrained (Unknown in the fixpoint, `dyn` once finalized - exactly
what a lambda no site could name always was). A site the callee-set
analysis says reaches it ALONE (`callee_set(what)` = {L}, not ⊤) gets the
instance for its argument types (`closure_instantiate_round`, keyed by
`template_sig_key`, cap `--max-instances`): a clone of the lambda at the
root (`FuncDeclStmt::closure_instance_of`), walked with the BASE's capture
symbols (`struct_capture_src` - at the root a capture name would find
nothing). `closure_site_inst` maps the site; `type_of`, `accumulate_call`,
`check_call`, `known_params`, the none/fit masks and the callee-set
analysis's binding (`cs_call`, `cs_eval`) all read the instance there.
Rules it already earned:

- **ONE closure object, one capture vector.** The engines call the base's
  object with the instance's body: an INSTANCE VIEW (`FuncObject::
  InstanceView` - the instance's descriptor, the base object's capture
  slots borrowed, `CaptureSlots::Borrow`, and `inst_base` holding the base
  alive), made per call by `closure_instance_value`, the one answer both
  engines share (the tree-walker's dispatch and InstanceSelectV,
  docs/vm-ops.md). A capture written by one instance is seen by every other.
- **THE COLLAPSE** (`stamp_closure_templates`): a closure template with ONE
  instance that serves every site reaching it, nothing else reaching it
  (`callee_escaped`, a multi-candidate site) and not in the REPL is MADE
  with the instance's descriptor (`FuncDeclStmt::closure_use`), its sites
  need no select and its base gets no chunk. That is the common factory
  closure (63_closures) and it costs nothing at a call; inference is the
  same either way. **A lambda the PARSER baked into a constant's value is
  never collapsed** (`tree_baked_funcs`, the same walk the #149 closure
  uses): `const POOL = [pure func(x) => ...]` holds a closure made at
  parse time with the BASE's descriptor, so a collapsed base had no code
  and a call through POOL aborted ("call to a chunk-less function").
- **A closure template's return type is WITHHELD until the loops are done**
  (`closure_loop_done`, func_static_type / type_of): a site whose instance
  does not exist yet must defer, or the base's untyped return would key the
  instances of the calls that use its result.
- **A template instance made mid-inference holds fresh lambda copies**, so
  `mark_closure_templates` runs again each round.
- **The base may not store an untyped value into a variable it does not
  own** (`base_shared_dyn`): such a store is no contribution (it would widen
  the variable for every instance and for the code outside), and is checked
  at run time against the variable's type instead - `rv_fit`, or the
  numeric coercion (`TypeSym::base_dyn_store` -> coerces_dyn). Element
  stores into a shared container are checked by the container's own type.
- The base's checked stores into a capture rely on the capture carrying
  its variable's declared type (*dyn-into-concrete COERCION*, the capture
  note).
- A REPL input's earlier closure is `pinned`: its later sites call the base
  (maintainer's decision 3). **And an earlier input's TEMPLATE instance is
  not reused for a signature holding a function whose return is still
  unknown** (`instantiate_round`: a key with an unsettled part): a withheld
  return makes two
  closures key alike, and the pinned instance's committed body would read
  the other closure's result as its own (`r : str` holding 2).
- **A MAPPING IS WITHDRAWN WHEN ITS SITE'S CALLEE SET GROWS** (each
  `closure_instantiate_round` re-checks every mapping against the current
  sets; the site joins `closure_site_barred` for good). The sets only grow,
  and a template clone made AFTER the mapping can add a candidate - `h =
  fn` in a template `set_h` - so a mapped site's instance return type had
  typed a float result as an int. Commit is non-monotone (`type = acc`
  each round), so the rerun fixpoint drops what the instance had given;
  `stamp_closure_templates` ML_CHECKs that no stale mapping survived.
- **A CALL THAT MAY RUN A BASE WITH AN UNSETTLED RETURN HAS NO TYPE**
  (`runs_unsettled_base`, consulted where `type_of` reads a function-typed
  callee's return). A base's return computed from its parameters stays
  Unknown for good, and the function-type JOIN under a multi-candidate
  callee takes the other candidate's return for an unknown one: a site that
  may call `typestr(x)`'s lambda or `x + 1`'s was typed `str` and the VM
  read the int as a string (a wild read). A ⊤ site asks every escaped
  closure template. The join hole itself is older (a function whose
  return finalizes `dyn` joined with a typed one) and remains for
  non-closure candidates.
- **THE AST INLINER MOVES a temp-bound argument, never copies it**
  (`splice_block_call`): a copied lambda is another function, with a
  fresh descriptor the instance stamps of the inlined sites do not name, so
  the inlined run called the base where `-ni` called the instance.
- **A BASE'S RETURN ITS PARAMETERS DECIDE IS NOT A TYPE (#84,
  2026-11-23)**: `contribute_ret` marks the round's `FuncInfo::ret_open`
  when a closure base returns a type with an Unknown in it, and the commit
  keeps the return Unknown (so `runs_unsettled_base` holds). The join had
  DROPPED the unknown one: `func [b] (x) { if (x == 1) return 1; return
  x; }` was typed `int`, and given "s" the JIT printed the string's
  address as an int, `-nj` aborted, the tree-walker threw.
- **A NAMED TEMPLATE'S BASE THAT MAY RUN IS ACCUMULATED TOO (#84,
  maintainer-set 2026-11-23: "since x is dyn in the base instance, the
  g = x assignment must require a runtime type check").**
  `mark_named_bases` (before the fixpoint) sets `FuncInfo::named_base`
  for the templates whose base can run - value-used, rebound, held by a
  baked constant, or named in another running base's body (the #149
  closure, as far as the tree tells it before any instance exists) - and,
  once the instantiation loops are done (`late`), every template a live
  call is still left on (its argument never settled - a closure base's
  call passing its parameter or its result - or past the instance cap),
  re-running the fixpoint for what that marks. **A name is resolved
  through its BINDING (`id_sym`), never matched by name**: a parameter
  shadowing a template's name made a never-called template run its
  checks, and two nested templates sharing a name kept only one - the
  #149 closure (`kept_bases`) had the same by-name match and left the
  other base uncompiled, so the VM aborted (chunk-less function); and
  `accumulate` walks such a body at `accum_base_depth > 0`, so
  `base_shared_dyn` turns its untyped stores into variables it does not
  own into run-time checks, exactly as for a closure base. Unlike a
  closure base, a named base RUNS UNTYPED (question 5's rule - a
  template reached through a value): its own variables are
  `TypeSym::in_named_base`, take no contribution (contribute,
  contribute_elem), finalize as untyped `dyn` (so a store of one into an
  outer variable is checked too - finalized `none`, it read as settled),
  and its return keeps the template's fallback. Not seen: a REPL
  template first used as a value in a later input. A single-target
  COMPOUND into a variable a base does not own is checked too
  (`base_dyn_lvals` feeds `res_fit`), and a local that received an
  Unknown and nothing settled but `none` / `dyn` finalizes as untyped
  `dyn` / `dyn?` (it was typed `none`, and `var r = <a base's result>; r =
  d;` was a DynRequiredEx).
  `tests/functional/144_base_dyn_store.my`.
- **A LOCAL GIVEN A VALUE OF NO TYPE IS CHECKED AT ITS STORE (#84):**
  `checked_type_of` - a declared type, else, for a local whose converged
  round received an Unknown (`got_unknown`, what a base's parameters
  give), the type its other values settled - stamps `rv_fit` / `res_fit` /
  `IdList::fits` (a numeric one converts instead, `coerces_dyn`): a closure
  base's `var s = "a"; s = x;` held the int it was given.

### THE CALLEE-SET ANALYSIS (#116, `calleeset.cpp.h`)

**The category error it fixes.** There are TWO different questions about
a callable value, and MyLang had been answering both with one mechanism:

 - **SHAPE** - *how do I emit the call, the window, the return?* Asked
   by the JIT, answered by the `Func` StaticType. N functions
   assignable to one variable share ONE shape, and one answer is
   exactly what the emitter needs - so `join`'s
   `if (static_type_equal(a,b)) return a;` shortcut is CORRECT for it
   and nothing here changes that.
 - **IDENTITY** - *is it always the SAME function?* Asked by
   devirtualization, by value-template instantiation, and by #115
   (typing a factory-returned closure's parameters from its call
   sites).

`StaticType::finfos` asks IDENTITY off the SHAPE object. Two distinct
functions routinely have equal types (`func sq(x) => x*x;` and
`func neg(x) => 0-x;` are both `func(?)->?`), so **every shape-level
equivalence is a place identity dies** - the `join` shortcut was the
first one found (fixed 2026-08-28) and the class is open-ended, because
"treat equal types as interchangeable" is what a type system is FOR.

**And the deeper flaw: `finfos` has no ⊤.** It cannot distinguish
*"nothing flows here"* from *"I have no idea"* - both are the empty set.
That is why `escaped_finfos` / `FuncInfo::value_escaped` exist at all (a
side ledger carrying the unknown the set cannot express), why that
ledger is structurally insufficient (it records members a join DROPPED
and says nothing about members that never ENTERED), and why
`finfos.size() == 1` was never a proof - #115 needed a UNIFORMITY rule
on top purely to survive it.

**The analysis**: a monotone least fixpoint over FUNCTION VALUES ONLY -
inclusion-based (Andersen-style), flow-insensitive, one abstract object
per container ALLOCATION SITE. Locations are `Sym(TypeSym*)`,
`Ret(FuncInfo*)` and `Elem(obj)`, keyed by PROGRAM LOCATION and never by
type. Every constraint is `dst ⊇ src` with ⊤ absorbing, so - unlike the
type fixpoint, which is deliberately Jacobi because a `join` CONFLICT is
order-sensitive - iteration order cannot change the answer.

**Queries**: `callee_set(e)` -> a set or ⊤; `callee_escaped(f)` ->
did f's value leave the analysed program. **A consumer must require
`|set| == 1 && !top`**; ⊥ is a real, different answer ("no function can
reach here" - a base TEMPLATE's parameter, since every call was
redirected to a clone) and must never be read as a MUST answer.

**⛔ THE FAIL-CLOSED DIRECTION IS ⊤, AND IT IS RULE 1, NOT PRECISION.**
A MISSING member is a wrong MUST answer: `{F}` where the truth is
`{F,G}` makes #115 type F's parameters from arguments G received, and
every unboxed tier downstream is built on that proof (*static types
imply runtime guards*). An EXTRA member costs an optimization. So every
path that cannot name what flows answers ⊤ - a builtin's result, a
value read out of a baked const pool, a caught exception payload, the
REPL's open world - and **`cs_eval`'s switch has NO `default`**, so
`-Werror=switch` forces every new `ConstructType` to be classified
rather than falling through as "no function here" (the
`esc_known_shape` rule: an unrecognised kind HIDES occurrences).

**⛔ THREE RULES IT ALREADY EARNED, all three found by its own `-dcs`
dump on the corpus, and all three in the UNSOUND direction:**

 - **`append` IS A WRITE, not an opaque builtin.** Treating every
   builtin as a black box loses the STORE, so `var fns = []; append(fns,
   mk(i));` left the array EMPTY and `fn(1)` answered ⊥ for a site that
   reaches five closures. A builtin handed a container makes its
   contents UNKNOWN unless what it does is modelled exactly, so a
   missing entry costs precision and can never cost soundness.
   **THREE KINDS ARE MODELLED (2026-11-27), and a wrong entry in any of
   them is a missing callee - the unsound direction:** a builtin on
   `esc_builtin_transparent`'s list (resolver.cpp, exported through
   resolver.h - its claim 4, "writes into no container it is handed",
   exists for this consumer) escapes nothing and leaves its containers
   alone; `append`/`push`/`insert` store exactly (`cs_builtin_store`);
   and `cs_builtin_passthrough` names the builtins whose RESULT comes out
   of their first argument, AT THE ARITY that calls nothing (`find`'s
   key form, `sort`'s comparator form stay opaque). Until then
   `len(fs)` made `fs[i](x)` an unknown callee - the commonest loop over
   an array of functions - and that unknown escaped every function in
   the program. Each rule has a `builtin:` row in the `-rt` callee-set
   test, watched failing with it removed.
 - **`None` IS "NOT PINNED YET", NOT "EMPTY"** - the inferencer's own
   defer-on-Unknown/None invariant. `var fns = [];` types the LITERAL
   `array<none>`, so a `can this hold a function?` gate that answered
   *no* pruned the allocation site before it existed.
 - **A BAKED CONST VALUE IS NOT IN THE TREE.** `const OPS = [sq];` folds
   to ONE `LiteralObj` at parse time, FuncObject and all
   (`const_pool_func.my`'s shape) - and so does the everyday `var a =
   [];`. A blanket ⊤ there is sound but makes the commonest container
   initialiser untraceable, so the value is WALKED, FuncObjects resolved
   back through `desc->decl`, with ⊤ only for what cannot be named.

**⛔ ⊤ ABSORBS, SO A SET THAT WIDENS TO ⊤ MUST RECORD WHAT IT
DISCARDS - THE LOSS LEDGER (2026-08-28).** `CsSet::set_top()` clears
the members; a consumer reading that ⊤ can still call them, so those
functions have left the analysable program and must be reported
ESCAPED. This is the SAME fact `escaped_finfos` carried in the type
lattice ("the members a join dropped"), at the layer where it is
complete: `set_top` is the ONLY way a non-empty set loses members
(`merge` with a ⊤ partner, and the `CS_MAX_SET` cap, both funnel
through it), so one hook catches every loss instead of an enumeration
of loss SITES that goes stale.

**It replaced the analysis's bluntest rule, and the numbers say why.**
The first version answered "an unnameable value escaped somewhere" by
escaping EVERY function in EVERY points-to set - measured firing on
**20 of 124** corpus programs, **31 of its 38 firings** from that
premise alone, with ZERO calls through an unnameable callee in the
program. Corpus-wide escapes **21 -> 10**; the C3 proven-param gate,
which had been blocking **1 corpus + 15 suite** stamps purely because
of this, now blocks **none**. The `a call THROUGH an unnameable callee
escapes everything` half REMAINS - that premise is real.

⛔ **AND IT MADE THE ANALYSIS BETTER, NOT JUST QUIETER**, which is the
half a "nothing regressed" check cannot show: `func g(a) {...};
var dyn h = g; h(1);` used to escape `g`, so value-instantiation
declined and `h` held the BOXED BASE. It now redirects `h` to the
monomorphized `g$0` and the indirect call runs typed code. C3 then
correctly declines to stamp `g$0` - an instance reachable as a VALUE is
dyn-launderable - which is its own `value_used` rule doing what it
says, not a lost optimization.

**⛔ A SET'S MEMBER ORDER IS THE FIXPOINT'S INSERTION ORDER, AND THAT
FOLLOWS POINTERS (2026-10-01).** `CsSet::funcs` is a vector in the order
members arrived, and the fixpoint visits locations keyed by `FuncInfo*` /
`TypeSym*` - i.e. by heap address. Two consumers turned that order into
emitted code: the guard chain of a multi-candidate value call (stamped
from `cs.funcs`), and value-template instantiation, whose
`std::map<FuncInfo *, ...>` iteration decided which instance was created
first and so which got the lower global slot. An `INT_TESTS` build, which
interns more strings, swapped `a1$0`/`a2$0` in `43_closure_twoway`, and
#107's `vdjcmp` non-perturbation check refused it. Both now order by the
declaration's monotonic `node_id`. **Anything that turns the analysis's
answer into code must impose a deterministic order first** - and an
ordered container keyed by a pointer is an unordered one.

**Testing it: `-dcs` is the ONLY possible oracle.** The analysis changes
no answer any program computes, so the five-mode differential,
`corpus_diff` and every fuzzer are blind by construction. The `-rt`
entry asserts the SET per constraint form AND a stated ⊤ per SINK, each
watched failing against a sabotage build (see the entry's header for the
six that fail and the one that is proven redundant instead).

**Status: increments 1-4 done - #116 IS COMPLETE.** #115 is migrated
(`snapshot_indirect_callees` asks `callee_set`/`callee_escaped`, and
closing the multi-site hole was the first thing the real answer bought
- see gate (c) above); 0 of 126 corpus programs changed. Increments
increment 3 migrated `value_instantiate_round` and DELETED
`finfos`/`escaped_finfos`/`note_escaped_into`/`drain_escapes`,
reverting the `join` union - `StaticType` describes shape and nothing
else again, and `stamp_proven_params` (C3) gained `callee_escaped` to
replace the half of `value_escaped` the ledger used to supply.

**Increment 4 handed the answer to the RESOLVER** via
`CallExpr::callee_fn` - the single function a call can reach, stamped
by the inferencer, read by the #93 ESCAPE ANALYSIS where its own slot
lookup fails (`f(x)` with `f` a parameter, or a closure in a variable,
has no global slot and used to poison the whole enclosing function).
⛔ **MEMORY-SAFETY-CRITICAL**: #93/#94 make a false "safe" a
use-after-free. Measured: `noesc_p_callee` 8 -> 4 corpus-wide,
`noesc_cs_named` 6, one function un-poisoned, and `arg_borrow`
UNCHANGED - the borrow set is identical, so the risk surface is a
latent one and the whole `param_escape_analysis` table was re-watched.
Full plan: `plans/callee-set-analysis.md`.

**⛔ TWO CONSUMERS WERE DELIBERATELY NOT WIRED, and the reasons are
rules:**

 - **the step-7 PROVER (`callee_of`)** decides whether a program
   COMPILES. The stamp exists only when inference ran, so wiring it
   there would make **`-nti` change whether a program is REFUSED**. An
   optimization may consult inference; a compile-error tier may not.
 - **`direct_func_slot`** is not an identity question at all - it
   records a global SLOT, backed by a runtime `is<FuncObject>` check,
   and the analysis cannot improve it without flow sensitivity it does
   not have.

Also measured and not built: **`esc_callback_fn` never fails on the
corpus** (`noesc_p_hobuiltin` is **0**), so migrating it would have
been inert. Measuring the poison counters BEFORE writing any code is
what redirected this increment from three consumers to the one with a
payoff.

## The value & type model (the subtle part)

- **`EvalValue`** (`evalvalue.h`) is a hand-rolled tagged union: a `ValueU`
  union plus a `Type *type`
  tag. It deliberately avoids `std::variant` — the comment in `flatval.h`
  records that `std::variant`
  made the whole interpreter ~50% slower on a simple loop. `size_type` is
  `uint32_t` (not `size_t`)
  specifically to keep `EvalValue` small and fast to copy.
- **`FlatVal<T>`** (`flatval.h`) is an `alignas(T) char[sizeof(T)]` buffer with
  placement-new ctors.
  It's what lets non-trivial C++ objects (`SharedStr`, `shared_ptr<…>`,
  `SharedArrayObj`) live inside
  the union. Because a union can't run their ctors/dtors, `EvalValue`'s
  copy/move/destroy route
  through **type-erased ops** (`TypeErasureOps` in `type.h`:
  `default_ctor`/`dtor`/`copy_ctor`/
  `move_ctor`/`copy_assign`/`move_assign`), which `TypeImpl<T>` (in
  `evaltypes.cpp.h`) implements via
  placement-new + `reinterpret_cast`.
- **`Type`** is a polymorphic operations table, **one singleton per kind**, held
  in the global
  `AllTypes` array (`types.cpp`) indexed by the `Type::TypeE` enum (`type.h`).
  Every operation —
  `add`, `sub`, `mul`, `lt`, `eq`, `is_true`, `to_string`, `len`, `subscript`,
  `slice`, `clone`,
  `hash`, `use_count`, `intptr`, … — is a `virtual` on `TypeTemplate` dispatched
  through the value's
  `type` pointer. The base implementations throw `TypeErrorEx`; a type "gains" a
  behavior purely by
  overriding the relevant virtual (see `src/types/int.cpp.h` for the canonical
  example). Binary ops
  **mutate the left operand in place**
  (`void add(EvalValue &a, const EvalValue &b)` does `a += b`).
- **`to_string` vs `to_string_repr`.** `to_string` is the plain conversion
  (`print`/`str` of a bare value: a string renders unquoted). `to_string_repr`
  (`type.h`, default == `to_string`) is the **repr** form used when a value is
  rendered *inside a container* and by the REPL `=>` echo: only `TypeStr`
  overrides it, returning the **quoted + escaped** literal (`quote_str` in
  `str.cpp.h`, the inverse of `unescape_str`). So `TypeArr`/`TypeDict`/
  `TypeStruct::to_string` call `elem.to_string_repr()` on their elements/keys/
  values — `["a", 1]`, `{"k": "v"}`, `P(name: "bob")` — matching how Python
  prints a list (a container's *own* repr is just its `to_string`, which already
  quotes its elements). The REPL echoes the top-level value via `to_string_repr`
  too, so a bare string echoes `=> "hello"` (IRB-style); `print`/`str` of a bare
  string stay unquoted.
- **`pretty` (REPL multi-line echo).** A third `Type` virtual
  (`pretty(a, indent, width)`, default == `to_string_repr`): a container whose
  single-line repr would overflow `width` from column `indent` is **expanded one
  element per line, indented, recursively**; anything that fits stays on one
  line. Only `TypeArr`/`TypeDict`/`TypeStruct` override it (each iterates its own
  elements and recurses via `EvalValue::pretty`). A dict/struct passes each
  *value's* actual start column (`indent + key + ": "`) as the child indent, so a
  nested value's fit check is accurate and its closing bracket lines up under the
  opening one. Used ONLY by the REPL `=>` echo (`r.pretty(3, ...)`, then
  `show_colorize` colors it line-by-line when color is on); `print`/`str` are
  unaffected. A small value still echoes on one line.
- **`bool` is a real scalar type (`t_bool`, `TypeBool` in
  `src/types/bool.cpp.h`).** `true`/`false` are its only two values (parsed to
  `LiteralBool`, `syntax.h`). It is stored in `EvalValue`'s `bval` union member
  (which aliases `ival`'s low byte; the `EvalValue(bool)` ctor zeroes the full
  `ival` first, so reading the slot as the int `0`/`1` is also valid). `bool`
  sits at the bottom of the numeric promotion chain **`bool <= int <= float`**:
  `num_bin_op` promotes a bool operand to `int 0/1` before dispatch, so
  `TypeBool` itself only implements `is_true`/`to_string`/`hash` (the hash
  matches the equal int `0/1`, so `true` and `1` are one dict key). Comparisons
  (`Expr06`/`Expr07`), logical ops (`Expr11`/`Expr12`, via `logop_loc`), and
  unary `!`/`-`/`+` produce a `bool` (`-true`/`+true` promote to int first); the
  `EvalValue` comparison operators read the result via `is_true()`, **not**
  `get<int_type>()` (a comparison result may now be a bool — `TypeArr::noteq`
  was the one internal consumer that had to switch). `MakeConstructFromConstVal`
  and `value_repr` (specialization-dedup key) handle bool. Bool-returning
  predicate builtins (`defined`/`isconst`/`isconstdecl`/`ispure`/`ispuredecl`/
  `startswith`/`endswith`/`isinf`/`isfinite`/`isnormal`/`isnan`) return a real
  bool; `int()`/`float()` accept a bool.
- **Mixed int/float promotion is centralized in `num_bin_op()`**
  (`evalvalue.h`), not in the type
  classes. The type virtuals are single-type: `TypeInt::add` only handles an int
  RHS, `TypeFloat::add`
  also accepts an int RHS (promoting it). `num_bin_op(a, b, &Type::op)` is the
  dispatch chokepoint:
  it first promotes a **bool** operand (either side) to `int 0/1`, then, when
  `a` is int and `b` is float, promotes `a` to float, so `int OP float` lands in
  `TypeFloat` and behaves identically to `float OP int` (and `bool OP x` like
  `int OP x`). **Dispatch binary
  arithmetic/comparison
  through `num_bin_op`, never by calling `a.get_type()->add(...)` directly** —
  every call site does
  (the `ExprNN::do_eval` ladder and compound-assign in `eval.cpp`, `EvalValue`'s
  `== != < <= > >=`
  operators, `builtin_sum`). It is a no-op for any non-`(bool/int,float)`
  operand pair, so string/array/etc.
  comparisons pass through unchanged. (Logical `&&`/`||` and unary ops are *not*
  routed through it.)
  Note for dict keys: an integer-valued float hashes as the equal int
  (`TypeFloat::hash`) so that
  `1` and `1.0`, which compare equal, are the same key.
- **The trivial / non-trivial boundary is `t_str`.** `TypeE` order matters:
  `t_none, t_lval, t_undefid, t_int, t_builtin, t_float, t_bool` (`< t_str`,
  trivial, stored inline,
  bit-copyable) then `t_str, t_func, t_arr, t_ex, t_dict, t_struct, t_box`
  (`>= t_str`,
  non-trivial, need the
  type-erased lifecycle ops). Hot paths branch on `type->t < Type::t_str` /
  `>= Type::t_str` (e.g.
  `EvalValue::clone()` short-circuits for trivial types). If you add a type, its
  position relative to
  `t_str` decides which machinery applies.
- `t_lval` and `t_undefid` are **internal pseudo-types**, never visible to
  scripts (blank entries in
  `TypeNames`). They tag the two special `EvalValue` payloads below.
- **`LValue`** (`evalvalue.h`) = an assignable slot: an `EvalValue` + `is_const`
  flag + an optional
  back-pointer (`container`, `container_idx`) used when the slot is an *element
  of an array* (needed
  for copy-on-write, below).
- **`RValue(v)`** collapses an `EvalValue` holding an `LValue *` down to the
  contained value, and
  throws `UndefinedVariableEx` if it holds an `UndefinedId`. Builtins and
  operators call `RValue(...)`
  on every operand. `Identifier::do_eval` returns an `EvalValue` wrapping
  `LValue *` when the symbol
  is found (walking the parent chain), else an `UndefinedId{name}` sentinel —
  *not* an immediate
  error, which is what lets `defined()` and declaration-vs-assignment logic
  work.
- **`EvalContext`** (`eval.h`) is a lexical scope:
  `map<const UniqueId *, LValue>` + `parent` pointer
  + `const_ctx`/`func_ctx` flags. The root context auto-loads `const_builtins`
    (always) and `builtins`
  (only when not a const ctx). A `Block` evaluates in a fresh child
  `EvalContext` — **except** a `scope_free` block (the resolver sets the flag
  when every declaration in it is a frame slot: no capture, nested-func name, or
  slot-budget overflow), which never touches the map and so runs its statements
  directly in the parent context, skipping the per-entry `EvalContext`
  build/teardown (a measurable win for loop/if/function bodies, re-entered every
  iteration/call). The root block always builds its context.
- **Slot resolution (`resolver.cpp`) bypasses the map for resolved locals.**
  The post-parse `resolve_names()` pass assigns slot indices so an
  `Identifier::do_eval` for a resolved local is an O(1) read of
  `EvalContext::frame->slots[slot]` instead of the `map`+parent-chain walk. A
  call's `Frame` (an inline slot buffer + heap spill past 8 — just
  default-constructed slots, **no liveness bitmask**, so **no 64-slot limit**)
  is created in `do_func_call` when `FuncDeclStmt::resolved`, and
  for the program's implicit "main" by `Block::do_eval` on the root block;
  nested blocks inherit the `frame` pointer.
  **Slotted: a function's params and its locals** (`var`/`const`, `for`-init,
  `foreach`, `catch` variables) **and top-level variables a function does NOT
  read** (`SymKind::local`, the current call's `frame`), **plus top-level
  FUNCTION names and every top-level variable a function DOES read**
  (`SymKind::global`, the program-wide global table — see next bullet), **plus a
  closure's captured variables** (`SymKind::capture`, the closure's per-instance
  vector — see *capture slotting* below), **plus builtins not shadowed by a user
  symbol** (`SymKind::builtin`, the program-wide builtin table — see *builtin
  slotting* below). So *every* name a script resolves — local, global, function,
  capture, or builtin — is an O(1) slot, never a scope-chain map walk; the
  resolver's pass 1 collects the names functions read (`escaped`) and pass 2
  routes an escaped top-level var into the global table rather than a main-frame
  slot. **Not slotted (stay in the map):** REPL top-level names (open-world
  redefinition). **A name declared in NO scope is a COMPILE error since
  FIX-1 (#130)** - `resolve_ref` refuses it rather than leaving it for the
  runtime map, which was guaranteed to fail anyway (the script map is empty
  and asserted). Two exemptions: a LAZY builtin's argument
  (`defined`/`isconst`/`isconstdecl` never evaluate it - they ask a question
  ABOUT the name, answered `false`) and the `_` placeholder. A name declared
  BELOW its use is NOT this error - see `Scope::all_names`, the whole-scope
  pre-scan that distinguishes them. The resolver does a forward
  lexical walk (no hoisting **for locals**), but since the TDZ (#131) a use
  that a LATER declaration in the same scope will shadow is a COMPILE error
  (`UseBeforeBindingEx`) rather than a read of the outer binding - so
  `var x = x + 1` is refused, where it used to read the outer `x`. Top-level
  *functions* ARE hoisted, binding and all — see the next bullet. **No per-slot
  liveness**: a slot is default-constructed when the `Frame` is built, and a
  local can only *resolve* to its slot AFTER its decl (forward resolution), so a
  re-entered loop body re-binds its locals via their decls (which re-run each
  iteration) and a use-before-decl is a compile error (the TDZ, #131) — so the
  slot's stale value is never observed. (This is why there is no
  script `undef`: removing a binding would need per-slot definedness; the REPL's
  `:undef` works on its map-resident globals instead.) Same-block duplicate
  declarations are caught here (`AlreadyDefinedEx`) so the runtime decl path can
  just overwrite. `Identifier::sym` and `FuncDeclStmt::{resolved, frame_size,
  slot_writes}` carry the results; `slot_writes` (per-slot write counts:
  write-once == 1 for a local, 0 for a never-reassigned param) is what the
  auto-const folder uses to find promotable write-once vars (see the
  const-evaluation section). The const-eval path runs before resolution, so pure
  funcs invoked at parse time use the map (`resolved` is still false then).
  **Slots also bypass the map on the WRITE side:** `handle_single_expr14`
  (`eval.cpp`) fast-paths an assignment / compound-assignment to a resolved,
  live, non-const local — it read-modify-writes `frame->slots[slot]` in place,
  skipping the `lvalue->eval()` → `LValue*` → `doAssign()` round-trip (it falls
  through to that general path when the slot is undefined or const, so the same
  errors still fire). When both the slot and the rhs are ints, a
  compound-assign (`+=`/`-=`/`*=`) does the op **directly** on the slot's int —
  no `num_bin_op` PMF dispatch, no copy in/out (`div`/`mod` stay general, for
  the zero check). And `Expr14::do_eval` has a sibling fast path for `local
  += N` with an **int-literal** rhs: it skips evaluating the literal node too
  (what an `i++` would compile to — there is no `++` operator). The literal is
  recognized by a cheap `is_lit_int()` tag check (`ConstructType::lit_int`),
  **not** a `dynamic_cast` — this path runs on every `i += 1`, so an RTTI
  lookup there is a measurable tax (it dominated tight `while`/`for` loops).
  `foreach` binds a resolved-local loop var the same way via `bind_loop_var`.
  All use `as_resolved_local`, a cheap `is_id()` tag check (`ConstructType::id`),
  not a `dynamic_cast`.
- **Top-level functions AND escaped variables are slotted in a GLOBAL table
  (`SymKind::global`).** A global symbol can't be a *frame* slot — a function
  body runs parented to its definition scope (`capture_root`, the program
  root), not the
  call site, so a global reference from deep in a recursion isn't in the current
  `frame`. Instead each top-level function AND each top-level variable some
  function reads gets a static slot in a program-wide **`GlobalFuncTable`**
  (`eval.h`: a plain `vector<LValue> slots` + a `defined` flags vector + a
  slot→name list for reflection — despite the name, it holds global *variables*
  too), reachable from any call depth via `EvalContext::gfuncs` (inherited from
  the parent; the root block owns the table). So `fib`/mutual-recursion/any
  named-function call AND any function's read/write of a global variable is an
  **O(1) table read, not a scope-chain map walk** — a real win on call-heavy and
  global-heavy code (`bench/09_fib`). A plain vector with **no slot limit** — a
  program may have any number of global functions/variables. The resolver
  **hoists functions AND top-level structs** before resolving bodies
  (`hoist_global_funcs` handles both; a struct name binds its descriptor in a
  global slot like a func — so `P(...)`/`P.CONST` are O(1) slot reads, not a map
  walk), so a forward / mutually-recursive reference resolves; for **variables**
  it instead
  records each function-side use site (`escaped_refs`) during pass 1 and stamps
  it `SymKind::global` after pass 2 has given the var its table slot (a var, not
  hoisted, gets its slot when its decl is walked). `resolve_ref` resolves a
  reference innermost-out (a closure's capture scope is searched before the
  global table, so a capture shadows a same-named global). A slot is `defined`
  only once its decl executes (a function by
  `FuncDeclStmt::do_eval`, a variable by `handle_single_expr14`'s global-decl
  branch), so a reference reaching a symbol before its definition runs reads
  "undefined" (same as the old map late-binding); `Identifier::do_eval`/
  `eval_int`/`eval_float` read the slot, the assignment fast paths in
  `handle_single_expr14` write it, and `globals()` enumerates the table's names.
  **A top-level var is global only if a function reads it AND it's in the
  OUTERMOST main scope** — a main nested-block local that merely shares a name
  with a global stays a frame slot (a function is parented to root, so it can
  only read an outermost top-level var); such a nested var legitimately shadows
  the global. A non-escaped top-level var stays a main-frame `SymKind::local`
  slot, so **auto-const (which only sees frame slots) is untouched** — only vars
  no function reads are promotable, exactly as before. **Top-level STRUCT names
  are hoisted into the global table too** (`hoist_global_funcs` handles both
  `FuncDeclStmt` and `StructDeclStmt`): a struct is a non-capturing named decl
  visible from any function body, so its name binds its type descriptor in a
  global slot exactly like a function (`StructDeclStmt::do_eval` writes the slot
  when `id->sym.kind == global`), and `P(...)`/`P.CONST` resolve to it — no map.
  **Non-top-level named decls are SCOPED global slots
  (`hoist_scoped_decls`).** A non-capturing function or struct declared inside a
  block (nested in a function body, an `if`/`for`/`{ }`) is *effectively global*
  (it closes over nothing), so it gets a real global-table slot — but via
  `add_anon_global_slot` (appended to `global_names` for the table size, **NOT**
  entered into `global_func_slots`) and registered **only in its lexical scope**.
  So it is **block-scoped** (resolvable just within that block, popped with it)
  and two same-named nested decls in sibling scopes get **distinct slots** and
  never collide. The block handler pre-scans and hoists these into the scope
  *before* walking the block's statements, so a forward/mutual reference within
  the block resolves. This makes nested functions/structs lexically scoped like
  variables (a script-visible change: a func in an `if`-block is no longer
  visible after it — previously only TOP-LEVEL block funcs leaked; function-
  nested ones already didn't). A **capturing** named func is excluded (it closes
  over locals, so it is the enclosing scope's local via `declare_masking`, as
  before) — though NOTE that the grammar rejects a capture list on a NAMED
  func everywhere (`func f[x]()` is a SyntaxError; captures are for closure
  EXPRESSIONS only), so that exclusion is dead in practice.
  **Known limitation (pre-existing):** mutual recursion between *sibling
  nested* functions doesn't resolve (each function's body resolves in its own
  scope stack, which doesn't see the enclosing scope's scoped globals) — it was
  already broken (a runtime `UndefinedVariableEx`), and stays so.
  **⛔ A BRACE-LESS BODY IS ITS OWN SCOPE — and getting there took three
  fixes to the same two functions (`pStmtDeclaresName` / `pWrapDeclBody` /
  `pBraceLessBody`, parser.cpp).** A declaration written as a brace-less
  `if`/`else`/loop body used to land in the ENCLOSING scope, unlike its
  braced form. The three ways that was wrong, in the order they were found:
  - **(2026-07-14, a CRASH)** a func/struct decl there — `if (c) func g() =>
    1;` — ABORTED the tree-walker: `hoist_scoped_decls` only pre-scans
    **Block** statement lists, so a bare-statement body's decl was never
    hoisted to a scoped global; it fell to `declare_masking` (a local map
    entry) and `FuncDeclStmt::do_eval`'s `ctx->emplace` tripped the
    asserted-EMPTY script map (`in_const_eval() || repl_mode`).
  - **(2026-08-08, a SILENT WRONG ANSWER)** a `var`/`const` decl there stayed
    visible after the statement even when the branch NEVER RAN, so its slot
    held `none` while inference still proved the declared type — and the
    engines then disagreed about a typed read of it:
    `if (runtime(false)) var x = 5; return x + 1;` **printed 1 under the
    JIT** (reading `none` as int 0), aborted `ML_VM_CHECK` under `-nj`, and
    threw `TypeErrorEx` in the tree-walker. The JIT is NOT at fault — it
    elides the tag check BECAUSE inference proved the type (see *static types
    imply runtime guards*), and that proof is sound only once a declaration
    cannot be skipped. **This is the general principle: a scoping hole is a
    TYPE-SOUNDNESS hole here, because every unboxed tier is built on the
    inferencer's proof.**
  - **(2026-08-08, an OPTIMIZATION CHANGING SEMANTICS)** the const-folded
    taken branch was hoisted UNWRAPPED, so const-eval changed scoping:
    `if (1) func g() {...} g();` worked by default and threw
    "Undefined variable 'g'" under `-nc`.

  The fix: `pBraceLessBody` parses a brace-less body inside its own const +
  CSE scope (pushed AROUND the parse — a `const` registers its VALUE as it is
  parsed, so wrapping the finished statement is too late for
  `if (c) const K = 7;`) and then `pWrapDeclBody` wraps it in a synthetic
  single-statement `Block` **iff it DECLARES** (`pStmtDeclaresName`: a
  `FuncDeclStmt`, a `StructDeclStmt`, or an `Expr14` carrying `pInDecl`).
  A non-declaring body is left ALONE on purpose — a blanket wrap would put an
  extra `Block` around `for (...) sum += a[i];` and perturb the shapes
  for-range and LICM match on, for no scoping benefit. **ADD TO
  `pStmtDeclaresName` if a new declaring statement form appears**; a missing
  kind silently restores the leak. Both halves have watched-failing coverage
  (`brace-less * is block-scoped` in tests.cpp: removing the `Expr14` case
  fails 5, removing the const-scope push fails the const one).
  Two subtleties that survive: a PURE expr-bodied `g` is const-folded/inlined
  at its call sites regardless of scope (a fold-vs-scope quirk, identical in
  both engines — the block-scoping tests must use an IMPURE func); and with
  the masked route gone, a SCRIPT's named func/struct decl ALWAYS has a
  global slot — the VM codegen's `gen_stmt` `ML_CHECK`s that invariant
  instead of falling back.
  **A NAMED func/struct decl BINDS AT SCOPE ENTRY, not where the statement
  sits (#134, 2026-08-08).** So a call to a function declared BELOW it works,
  mutual recursion works regardless of order, and a struct can be constructed
  above its `struct` line — at EVERY scope, not just the top level. Sound
  because such a declaration cannot depend on the enclosing frame: the grammar
  REJECTS a capture list on a named func (`func f[a](x)` is a SyntaxError —
  captures are for closure EXPRESSIONS only) and a named func's body is
  parented to `capture_root`, the program root, so it cannot read an enclosing
  local either. A LAMBDA is deliberately excluded: `var f = func(x) {...}` is
  an `Expr14` var declaration, so it keeps its declaration-point binding and
  its TDZ — its capture snapshot must happen where it is written.
  TWO twins that must stay in lockstep, or the engines diverge on WHEN a name
  becomes callable: `bind_hoistable_decls` (eval.cpp, both the scope_free and
  general Block paths) and `gen_stmts`' decls-first emission (codegen.cpp).
  **Re-entering a block re-runs them**, so a decl in a LOOP BODY is still
  re-bound per iteration exactly as before.
  ⛔ **MEASURING THIS NEEDS AN IMPURE CALLEE AND A `runtime()` STRUCT ARG.**
  A tiny func is INLINED at the call site and a const-arg construction is
  CONST-FOLDED — either makes a test pass without the binding ever being
  needed, and both masked this bug for a long time (they are why the earlier
  claim "top level already works" was believed).
  **THREE PASSES MUST AGREE ON THIS, and the third was the last to learn
  it (#136).** The resolver hoists the names (`hoist_scoped_decls`), the
  engines bind them at scope entry (above) — and the INFERENCER's
  structural pass has to pre-declare them per BLOCK too. It did that only
  for the root (`hoist_globals`); inside a block it walked declarations in
  statement order, so a call above the declaration got a callee whose
  static type had not settled to `Func`, `annotate_hints` left
  `CallExpr::vm_direct_func` false, and the codegen REFUSED to lower the
  call (`NotLoweredEx`) while the tree-walker ran it. A struct used above
  its `struct` line typed as `none`, so `p.x` became a bogus
  `NullabilityEx`. The tell is `typestr`: `func inner()` before the decl
  vs `func()->int` after, where the top level said `func()->int` in both.
  **If you add a fourth pass that cares about declaration order, it needs
  the same pre-scan.**
  **⛔ AND THE PARSER NOW ORDERS THE TREE, WHICH IS WHAT MAKES ALL OF THEM
  AGREE (question 21, decision A, 2026-11-16).** `pBlock` ends with a stable
  sort of the block's statements: named func/struct decls first, then the
  RUN-TIME `const` decls (a container, a function, a type alias) in source
  order, then the rest - so a const binds at scope entry too, and a read
  above its line sees it in every engine (the optimizers folded some such
  reads and others raised UnboundSymbolEx, a RULE 2 divergence). The twins
  above were not enough on their own: `compile_scalar_body` (loop and `if`
  bodies) emitted a func decl where it was written, so a call above it in a
  loop body raised UnboundSymbolEx under `-ni -nj` alone. Every pass and
  every lowering walks the ordered tree, so no new one can miss it. A
  const's value is computed while parsing and can name only what is above
  it, so moving it changes no value; a const SCALAR has no run-time decl
  (the parser substitutes it) and stays declare-before-use. The REPL's
  INPUT keeps its order (`push_const_scope` false: it runs statement by
  statement, and its echo reads the last one) - which is why
  `emit_ctor_guard` (a construction through a global alias reads the alias
  first) still exists: in a script the alias is always bound by then.
  **Scope, still map-bound:** lambdas (anonymous — no name binding; their
  params/locals ARE slotted) and, in the **REPL** (top-level names stay
  redefinable), all top-level names; template-instance clones, inserted before
  resolve_names, ARE hoisted. **Optimizer-inserted `name$sN` specialization
  clones**, though created *after* the hoist, are ALSO given a global slot in
  SCRIPT mode (the Inliner appends the clone name to the root block's
  `global_func_names` and stamps the clone decl + the redirected call's callee as
  `SymKind::global`) — so a specialized call is an O(1) slot read, not a map
  walk. In the REPL (no global table) a spec clone stays map-resident.
- **The script runtime symbols map is EMPTY (asserted).** Once const-evaluation
  finishes, a SCRIPT (not the REPL) has 100% of its names slotted (locals/
  globals/captures/builtins/spec clones/structs/nested decls), so the runtime
  `EvalContext::symbols` map is never a resolution fallback. The script root
  therefore loads **no** builtins into the map (they are `SymKind::builtin`
  slots); only a const-eval root (`const_builtins`, for parse-time folding) and
  the REPL (both, open-world) populate it. `EvalContext::repl_mode` (a new
  inherited flag, set on the REPL runtime root) distinguishes the REPL. The
  invariant is enforced: `emplace` asserts `in_const_eval() || repl_mode`, and
  `lookup` asserts `in_const_eval() || repl_mode || symbols.empty()` —
  `in_const_eval()` walks the parent chain for a `const_ctx` ancestor, because
  AutoConst folds pure functions in throwaway non-const args contexts whose ROOT
  is the const `cctx` (so a struct/func decl inside a folded body legitimately
  emplaces into a discarded map). Since FIX-1 (#130) a genuinely-undefined
  name is refused at COMPILE time, so that runtime path is now reachable only
  in the REPL (open world) - which is exactly why the invariant holds.
- **Captured variables are slotted (`SymKind::capture`).** A closure's explicit
  `[x,y]` capture list is snapshot into a per-instance **`CaptureSlots`**
  **`FuncObject::capture_slots`** at closure creation (`func.cpp.h`), in
  declaration order; a body reference to a captured name resolves to
  `SymKind::capture` + its index there, read/written via **`EvalContext::
  captures`** (the called closure's vector, set in `do_func_call`, inherited by
  nested blocks) — an O(1) slot, **no map walk**. This storage lives in the
  `FuncObject`, NOT the per-call `Frame`, because a mutable-by-value capture
  must **persist across calls** to the same closure (a counter) — captures are
  per-closure-instance, not per-invocation; the per-call Frame would reset them.
  The resolver gives each function a **capture scope** (outermost, so a param
  shadows a same-named capture) with `SymKind::capture` indices in a slot space
  separate from the frame's `next_slot` (`process_function`). Capture indices
  match the ctor's fill order, so a nested capture chain
  (`func[a]{func[a,b]{…}}`) resolves correctly — the inner's capture-list entry
  reads the middle's capture/param slot, snapshot into the inner's capture slot.
  `Identifier::do_eval`/`eval_int`/`eval_float` read a capture slot;
  `handle_single_expr14` writes it (the shared `slot_rmw` helper backs the local
  / global / capture assignment fast paths). `clone()` of a capturing
  `FuncObject` deep-copies `capture_slots` (independent per clone); a
  non-capturing one clones to itself (the `capture_slots.empty()` check in
  `TypeFunc::clone`). **`CaptureSlots` (eval.h) is a hand-rolled tiny vector,
  not a `std::vector`** (G2, 2026-08-06): `inline_cap` (2) slots live inside
  the `FuncObject`, so the common closure — every capture list in bench/,
  samples/ and tests/functional/ is exactly ONE name — allocates NOTHING,
  and only a wider list takes a heap buffer. **Its data pointer MUST stay the
  FIRST member**: the JIT walks `ctx->captures->data()` as a bare
  `mov r9,[rax+0]` (`emit_ctx_chain_r9`), which is where libstdc++ puts
  `vector`'s `_M_start`; a `static_assert` in `layout_contract()` enforces it.
  A `CaptureSlots` is neither movable nor assignable, since its pointer may
  point into itself.
- **Builtins are slotted (`SymKind::builtin`).** A builtin reference the
  resolver couldn't shadow with a user symbol resolves to `SymKind::builtin`
  plus an index into the program-wide **builtin table** (`builtin_slot`,
  `types.cpp`: a flat `vector<LValue>` built once from `const_builtins` +
  `builtins`), read by
  `Identifier::do_eval` — an O(1) slot, **no scope-chain map walk for `print`,
  `len`, `max`, …**. With this, a compiled script's runtime `EvalContext::
  symbols` map is **empty and never a resolution path** (asserted — see *The
  script runtime symbols map is EMPTY* above): the map is populated only by the
  REPL (open-world redefinition) and the parse-time const-evaluator (which runs
  before slots exist). Since FIX-1 (#130) such a name is a COMPILE error in a
  SCRIPT, so that path is now REPL-only. **A user symbol always wins** — the
  resolver checks scopes (local/param/capture)
  then the global table (user functions + escaped vars) BEFORE the builtin
  table, so a `func len(x)` shadow resolves to `SymKind::global` and the builtin
  is unreachable by name (`var <builtin>` for a *const* builtin is still a
  parse-time `CannotRebindBuiltinEx` via the parser's `declExprCheckId`,
  untouched). Builtin resolution for a function-body name is **deferred** to
  post-pass-2 alongside escaped-ref stamping (`stamp_builtin`), because a user
  `var print` read by a function (vars aren't hoisted) must still win — a user
  global, else a builtin, else the map. Table entries are forced **is_const**,
  so an `aBuiltin = x` assignment to an unshadowed builtin still raises
  `CannotRebindBuiltinEx` and the shared singleton table can't be corrupted
  (it outlives any one program, e.g. across `-rt` tests). **Const-context
  subtlety:** in a const-eval context (`AutoConst` / the inliner's `refold`,
  both `cctx(nullptr, true)`) `do_eval` makes a SymKind::builtin read return
  `UndefinedId` for a *runtime* builtin (only `const_builtins` are visible
  there, mirroring the const `EvalContext`) — so an `append()`/`print()` call
  stays unfoldable (those passes catch the resulting `UndefinedVariableEx` to
  keep it a runtime call); without this an `append(const_arr, …)` would be
  wrongly evaluated at compile time. Not used in the REPL (builtins stay
  map-resident, so they remain redefinable).
- **`UniqueId`** (`uniqueid.h`) interns identifier strings in a global
  `std::set`; symbols are keyed
  by the interned *pointer*, so lookup is pointer comparison. (Global mutable
  state lives in
  `types.cpp`: `UniqueId::unique_set`, `EvalContext::builtins`, `AllTypes`,
  `empty_str/empty_arr/none`.)

## Evaluation specifics worth knowing before editing `eval.cpp`

- **`return`/`break`/`continue` are signaled via `FlowState`, NOT C++
  exceptions.** Each
  `EvalContext` carries a `FlowState *flow` (`eval.h`) pointing at one
  `FlowState` (a `type` enum + an `EvalValue value`) per *function invocation*:
  function-boundary contexts (`func_ctx`) and the root own theirs, nested
  blocks/loops inherit the parent's pointer (so a fresh one per call —
  recursion never shares).
  `BreakStmt`/`ContinueStmt`/`ReturnStmt::do_eval` just set `ctx->flow->type`
  (and `->value` for ret)
  and return; `Block::do_eval` stops its statement loop the moment
  `flow->type != none`; the loop
  evaluators (`While`/`For`/`Foreach::do_iter`) consume `brk`/`cont` (resetting
  to `none`, with `for`
  still running its `inc` on `cont`) and let `ret` pass through; `do_func_call`
  reads `flow` after the
  body and returns `flow->value`. `finally` (the scope guard in
  `TryCatchStmt::do_eval`) *suspends* an
  in-flight signal around the finally body, then resumes it (unless finally
  raises its own). This
  replaced exception-based control flow because a C++ `throw` costs ~1.6µs here
  (heap alloc + DWARF
  unwinding, irreducible by build flags) and `return` fires constantly — see
  `bench/` for the ~9×
  speedup on recursion. **Only genuinely exceptional control flow still throws
  C++ exceptions:**
  runtime errors (`RuntimeException` subclasses), user `throw`
  (`ExceptionObject`), and `rethrow`
  (it raises `FlowState::handling`, the exception the innermost RUNNING
  catch body of the invocation handles, so a `try` around the `rethrow`
  inside that body catches it, as in the VM - question 8; the private
  `RethrowEx` it threw instead reached only the catch's own `do_catch`,
  skipping that `try`) — caught by `do_catch`/`TryCatchStmt`.
- **⛔ EVALUATE OPERANDS INTO LOCALS, LEFT TO RIGHT - NEVER AS TWO
  ARGUMENTS OF ONE CALL (2026-10-05).** C++ leaves the order of a call's
  arguments unspecified and GCC evaluates them RIGHT TO LEFT, so
  `typed_cmp(op, a->eval_int(ctx), b->eval_int(ctx))` ran `b` first: in a
  GCC-built tree-walker `a() < b()` and `x[f():g()]` called the right
  operand first, while the VM, the JIT and a clang build went left to
  right (RULE 2, printed output). Found by the value-class work, which had
  to restructure exactly that line; pinned by
  `tests/functional/62_eval_order.my` (an event log - a value assertion
  cannot see a reorder).
- **⛔ A PARAMETER THAT IS NOT `opt` NEVER HOLDS `none` - THE BIND
  REFUSES IT (RULE 1, 2026-10-05).** The static check refuses an `opt`
  argument, but a `dyn` value is non-opt by type and may hold none at run
  time, so every bind path checks: the tree-walker's `bind_param` (first
  thing, before the coercion; and `do_func_bind_params` now EVALUATES
  EVERY ARGUMENT before the arity check and the binds, as the VM's staged
  run always did - it used to evaluate each argument just before its own
  bind, so a refusal skipped a later argument's side effect); the generic
  dyn-callee op and the callback invoker (`bind_fault`, eval.h); and
  for `CallV`/`CachedCallV`/`CallValueV`, whose native tiers bind raw, a
  `CheckNoneArgsV` that codegen emits before the call ONLY where
  `CallExpr::check_args()` holds - a none, or (#49) a misfit, may reach
  the bind (docs/vm-ops.md has the rules). The
  AST inliner keeps such a call a call (`Inliner::binds_none`). **Two
  facts other passes may lean on:** a non-opt parameter never written in
  its body cannot hold none (the inferencer's mask and the inliner clear
  such an argument), and an operator chain or a non-none literal cannot
  evaluate to none (`CallExpr::arg_never_none`). A new bind path must
  call `bind_fault` or sit behind the op; a new call op that binds
  raw must be preceded by it.
- **⛔ `&&` / `||` SHORT-CIRCUIT — in THREE places that must agree (#138,
  2026-08-09).** The determining operand (false for `&&`, true for `||`) stops
  the chain: the rest is not evaluated, so its side effects do not happen and
  its errors are not raised. Before this only the CONST-FOLD skipped the tail,
  so `const F = false; F && side()` skipped it while
  `runtime(0) > 1 && side()` did not — the same operator, two behaviours,
  decided by whether const-eval could see the operand.
  The three implementations are **`Expr11`/`Expr12::do_eval`** (the boxed
  tree-walker), **`TypedScalarExpr::eval_int_body`'s `Cat::logical`** (the M8
  typed form), and **`emit_logical_chain`** (codegen — a logical chain is the
  one boxed chain that is NOT a straight op run: it needs real branches, one
  `JumpUnlessTrueV` per operand plus an extra `Jump` for `||`, every path
  writing the SAME dst). Which form a node gets is an inference detail the
  program cannot see, so a divergence between them is invisible until it
  bites. **A VALUE assertion cannot test any of this** — `a && b` was always
  `bool(a) && bool(b)`, so only side effects and errors changed; test with a
  call counter or a would-throw tail.
- **`Construct::eval()` wraps `do_eval()`** to attach the node's source `Loc` to
  any in-flight
  `Exception` that doesn't already carry one — this is how runtime errors get
  pointed at source.
  Override `do_eval`, not `eval`.
- **Function call scoping is lexical/closure-based, and the call model is
  AST-FREE.** `do_func_call` binds params into an `args_ctx` whose parent is
  the function's **`capture_root`**, not the call site. A `FuncObject` holds a
  **`const FuncDescriptor *`** (funcdesc.h — NEVER a `FuncDeclStmt*`), the
  per-instance **`capture_slots`** (captured values, read via
  `SymKind::capture`; snapshot at creation from the descriptor's RESOLVED
  capture kind/slot list via **`read_sym_lv`**, the descriptor twin of
  `Identifier::do_eval` — no capture Identifier is evaluated), and
  **`capture_root`** — the program root (`EvalContext::root`), which
  the body's `args_ctx` parents to so it reaches `gfuncs` + the builtins map.
  **⛔ `read_sym_lv` IS THE DISPATCH; `read_sym` IS A WRAPPER OVER IT
  (#114, 2026-08-27)** — every answer either can give except an
  `UndefinedId` is a slot, and `read_sym` boxed its ADDRESS into an
  `EvalValue` purely so the caller could unbox it again with `RValue()`.
  The capture snapshot took the slot directly and built its `LValue` in
  place, turning FOUR `EvalValue` lifecycle events per captured value
  (box the address, copy out, move in, destroy the temporary — each with
  its own `type->t >= t_str` test) into ONE. `read_sym_lv` returns null
  EXACTLY where `read_sym` answers `UndefinedId`, i.e. where the
  following `RValue()` throws, so a caller's fallback is the ERROR path
  and the two cannot disagree about a value. **`EvalContext::root`** is
  the same shape one level down: inherited from the parent like `frame`
  / `gfuncs` / `captures`, where `get_root_ctx` used to WALK the parent
  chain per closure. The trade is one store per EvalContext against one
  walk per closure, and it is lopsided the right way *because the VM+JIT
  call protocol builds no EvalContext per call* — measured at ~30k Ir of
  EvalContext construction in a program that creates 400,000 closures.
  Together: **113 -> 85 Ir per closure creation, 63_closures -4.22% Ir
  and 0.95x wall.**
  That used to be an `EvalContext capture_ctx` BY VALUE, an empty node whose
  only job was to be that parent; constructing one cost ~39 Ir per closure and
  carried a `std::map` nobody wrote, and since the ctor inherits
  repl_mode/frame/gfuncs/captures from the parent and the node passed all four
  through unchanged, parenting straight to the root is byte-identical (G2).
  Binding reads the descriptor's `ParamDesc` snapshot (uid, opt, const,
  decl_type); the tree-walker reaches the body via `desc->decl` (null after
  the `-vm` AST teardown, where every call runs the compiled chunk). The
  descriptor is created by the `FuncDeclStmt` ctor, param-synced at parse end
  (`sync_params`, also after a template/spec clone gets its synthetic id),
  and holds the SINGLE storage of `resolved`/`frame_size`/`min_args`/purity/
  `display_name`/`cache_results`/`vm_chunk` — the compiler passes write it
  directly (no decl-side copy to drift). So functions cannot see caller
  locals or globals, only captures (and, for pure funcs, only consts +
  params). Builtins are different: they receive the **caller's `ctx`** and
  the **unevaluated** `ExprList`.
- **Devirtualized direct calls (`DirectCallExpr`, `syntax.h`).** When the
  resolver proves a `CallExpr`'s callee is an identifier bound to a global-table
  slot (a top-level/scoped function, an escaped global, or a struct descriptor),
  it records the slot on `CallExpr::direct_func_slot`, and a slot-based swap pass
  at the end of `resolve_names` (`devirtualize_direct_calls`, run after the
  inliner so spec clones + redirected calls are covered, before
  `specialize_types`) replaces that `CallExpr` with a **`DirectCallExpr`** (a
  subclass; `CallExpr` is no longer `final`). Its `do_eval` reads the callee
  **straight from the global slot** and, when the slot holds a `FuncObject`,
  jumps to `do_func_call` — skipping the generic callee eval (the
  `Construct::eval` wrapper + `Identifier::do_eval`), the `RValue` copy /
  refcount bump, and the `Builtin`/`FuncObject`/`StructTypeDef` dispatch. A
  runtime `is<FuncObject>` check keeps it sound: a struct construction
  (`P(...)`, a global-slot call too), a slot reassigned to a non-function, an
  undefined slot, or the REPL (no global table) **falls back to
  `CallExpr::do_eval`**. It is a SEPARATE node, not a flag on the hot
  `CallExpr::do_eval`, precisely so the plain-call path (builtin / closure /
  lambda calls) is left byte-for-byte unchanged. **Effect:** ~15% on
  `bench/09_fib_recursive` and call/recursion/dict-heavy code; neutral on the
  broad suite (most micro-benchmarks aren't call-bound). Never set in the REPL
  (top-level names are map-resident, not global slots), so REPL calls stay plain
  `CallExpr`. coderender / serialize treat a `DirectCallExpr` as the `CallExpr`
  it subclasses.
  The same swap also specializes a call whose callee is an **unshadowed builtin**
  (`SymKind::builtin`) into a **`DirectBuiltinCallExpr`**: the builtin table is an
  immutable singleton, so it **bakes the builtin's function pointer** at compile
  time (`builtin_slot(slot).getval<Builtin>()`) and `do_eval` calls it straight
  (`builtin.func(ctx, args.get())`) — even leaner than `DirectCallExpr` (no slot
  read, no `defined` check, no soundness fallback, since a builtin is always
  callable and never reassigned). The builtin still gets the **caller's `ctx`**
  and the **unevaluated** args, and `do_eval` reproduces the generic path's
  argument-list loc stamping so **error reporting is byte-identical**. **Effect:**
  ~20% fewer instructions on `bench/40_math_builtins` (cheap builtins in a tight
  loop, where the per-call dispatch dominated); negligible where the builtin body
  dominates (`sort`, big-array `sum`). Like `DirectCallExpr`, it is a separate
  node so `CallExpr::do_eval` is untouched; never created in the REPL.
- **Trailing `opt` parameters are skippable at the call site.** The
  `do_func_bind_params` overloads (`eval.cpp`) accept any arg count in
  `[FuncDescriptor::min_args, nparams]` and bind each omitted trailing param
  to `none`. `min_args` is `1 + the index of the last non-opt param` (0 if
  all opt), computed EAGERLY by `sync_params` (the old lazily-cached
  `min_args_cache` is gone) — so a non-opt param *after* an opt
  one raises the minimum and can't be skipped (`f(x, opt y, z)` still needs 3).
  The inferencer's `check_call` enforces the same `[min, nparams]` range
  (`WrongArgCountEx` with a "MIN to MAX" message); no per-call type contribution
  is needed for the omitted params, since an `opt`-declared param is already
  typed `opt T` at finalization (so the body must null-check it). The inliner /
  tail-inliner / specializer all bail on an arg-count ≠ nparams mismatch, so an
  under-arity call simply runs through `do_func_call` at runtime (correct).
- **Const parameters.** A param declared `const` (`func f(const x, y)`, parsed
  by `pFuncParam`, flagged `Identifier::const_param`) may not be REASSIGNED -
  a compile error from the resolver (a `const` param with a nonzero body
  write count → `CannotRebindConstEx`); a struct, box or class it holds is
  read-only by the inferencer's `check_const_param_store`. **Every parameter
  is BOUND mutable at run time** (`bind_param`), in every engine and during
  const-eval too: the binding's const-ness used to reach the tree-walker's
  in-place builtins, which refused `append(a, 9)` through a `const a` (and
  sorted a copy) where the VM changed the caller's array, and a callback a
  builtin ran at compile time could not reassign its own parameter (2026-10-11,
  RULE 2). A deeper `const` is plans/immutable-views.md. A plain param the
  resolver finds is never reassigned (`slot_writes == 0`) is tagged
  `auto_const_param` (effectively const; used by `isconst()`).
- **`clone()` semantics differ by capture.** A non-capturing `FuncObject` clones
  to *itself* (shared
  `shared_ptr`); a capturing one is deep-copied (its `capture_slots` vector
  copied) so each clone has independent
  captured state. This is
  the mechanism behind the counter/closure examples in the README. (Decided by
  `capture_slots.empty()` in `TypeFunc::clone`.)
- **Multiple assignment & array expansion** all funnel through `Expr14` +
  `handle_single_expr14`. An `IdList` lvalue with an **array** rvalue
  destructures element-wise (`var a,b = [1,2]`); with a **non-array** rvalue it
  spreads the same value to each (`var a,b = 0` → both 0 — a deliberate
  convenience). Both the multi-assign array case (`handle_single_expr14`) AND
  `foreach` array-destructuring (`do_iter`) are **STRICT**: the array must have
  EXACTLY as many elements as targets, else `TypeErrorEx` ("cannot unpack an
  array of length M into N variables"). The old lenient behavior — pad short
  with `none`, drop extras, treat a scalar element as the first value — was
  removed (it hid bugs and blocked a native lowering to plain scalar reads).
  `foreach` runs strict on both engines (the VM falls back to `do_iter` for
  unpack). The `indexed` keyword rides the same path. **`_` is the destructuring
  PLACEHOLDER** (`Identifier::is_underscore`, syntax.h): in an `IdList`
  destructure target OR a `foreach` loop-var position it is NOT declared and NOT
  bound (its array slot is skipped), so it may **repeat** (`var a, _, _, d =
  [1,2,3,4]`) and reading it is an `UndefinedVariableEx` — but it still **counts
  toward the strict arity**. It is skipped at four sites: the two eval binders
  (`handle_single_expr14`'s `IdList` loop, `bind_loop_var`) and the two declare
  paths (resolver `declare_lvalue` IdList + the foreach loop, inferencer
  `declare_target` IdList + the walk_struct foreach — which also skips its
  no-`var` shadow check for `_`). **`_` is RESERVED** — it may ONLY appear in a
  skipped placeholder position: a readable declaration of it (a single `var`/
  `const`, a parameter, a `catch` var, a function name) is a compile
  `SyntaxErrorEx`, enforced by ONE guard in the inferencer's `new_sym` (every
  such name funnels through it, while the destructuring/foreach `_` is skipped
  *before* reaching it — so the guard reserves `_` without touching the
  placeholder). It runs for script + REPL + `-nti` (the structural pass). A `_`
  **struct field** or **dict key** is still allowed (a member/key accessed via
  `.`/`[]`, not a bare readable identifier).
- **`++` / `--` (`IncDecExpr`, `syntax.h`)** — C-style pre/postfix increment and
  decrement, **int/float only**. `IncDecExpr::do_eval` evaluates the operand
  exactly ONCE via two paths: when the inferencer proved it int/float (`th` is
  `i`/`f` — the usual case, incl. flat-array elements and POD fields that have
  no `LValue`) it routes the mutation through `handle_single_expr14`
  (`operand += 1`), reusing every store fast path (slot, flat array, COW,
  struct), the store reporting the value it replaced (`old_out`, through
  `handle_single_expr14` / `subscript_store` / `member_store` /
  `flat_store_core`), which postfix returns. ⛔ It used to DERIVE `old = new
  ∓ 1`, which is exact for an int and not for a float: `(0.1 + 1) - 1` is not
  0.1, `(1e-20 + 1) - 1` is 0.0, and -0.0 came back +0.0 (the tree-walker for
  every lvalue but a local, the VM's IncDecChainV for an impure index;
  `tests/functional/67_incdec_exact_old.my`). A `dyn`/un-hinted operand goes
  through a read-modify-write so the int/float requirement is enforced at
  runtime - for an element or a field, ONE implementation every engine
  shares (`dyn_incdec_elem` /
  `dyn_incdec_member`, eval.cpp: the tree-walker, the VM's
  IncDecElemCheckedV / IncDecMemberCheckedV and IncDecChainV's tier 3). A
  flat array's element and a POD field have no `LValue`, so a rooted one
  is read, checked and stored back as `+= 1` stores it; until 2026-10-05
  all four copies raised NotLValueEx there, so every `a[i]++` under -nti
  failed. The
  **inferencer** types it (`type_of` = `operand ± 1`) and the **check pass**
  rejects a non-lvalue, a `const`, or a non-int/float operand (bool included) at
  compile time — `var b=true; b++` is a `TypeMismatchEx`, not a silent int.
  The **resolver** counts it as a write (`count_write`), so a `++`'d var is not
  auto-const-promoted; the **inliner** refuses to inline an expression body that
  reassigns a SCALAR param (`func f(x)=>x++` — `mutates_a_param`), since the
  param is a by-value copy (a mutation *through* a param — `a[i]++` — is
  allowed: an array is a reference, so inlining matches the call; through a
  struct param - `p.x++` - the argument is temp-bound instead, since a
  struct is a value). Lexing is maximal-munch, so `--1` is
  decrement-of-`1` (a compile error, like C), not `-(-1)`.
- **Dict access: throw-on-missing-read, insert-on-write, or default.**
  `TypeDict::subscript(what, key, for_write)` and `MemberExpr::do_eval` (which
  share the logic) handle a missing key by: returning the dict's default (a
  *default dict* from `dict(default_value)`, `DictObject::{has_default,
  default_val}`); else, on a **plain-assignment target** (`for_write`),
  auto-vivifying (insert `none`/default) so `d[k] = v` inserts; else **throws**
  `KeyNotFoundEx` — so a *read* or *compound assign* (`d[k]`, `d.k`, `d[k]+=1`)
  of a missing key in a plain dict throws rather than yielding `none` (the read
  is non-`opt`). `for_write` is `EvalContext::assign_target`, set by
  `handle_single_expr14` only for `op == assign` and **consumed** by the
  outermost subscript/member (so a nested base like `d[k1]` in `d[k1][k2]=v` is
  read, not vivified). `get!()`/`get()` are the explicit fail-fast / nullable
  accessors. A `const` dict folds known-key reads at parse time (a known-missing
  key therefore throws at *compile* time). The clone paths
  (`TypeDict::clone`, `clone_to_mutable`, `make_const_clone`) preserve
  `has_default`/`default_val` (`dict()` stays a const builtin, so `dict(0)`
  folds — hence the clone-preservation matters).
- **Typed (M8) dict read fast path.** When the inferencer proves `d.k` / `d[k]`
  is a non-null int/float (a `dict<_, int>`/`<_, float>` value), the specialized
  arithmetic calls `MemberExpr`/`Subscript::eval_int`/`eval_float`. Those read a
  **present** key's value directly via `dict_present_value` (`eval.cpp`) — no
  re-evaluation of the base. The OLD code fell through to `Construct::eval_int`,
  which re-ran `do_eval` and **re-fetched the dict** (a double eval per access);
  removing that is why `bench/25_dict_member` beats CPython. A **missing** key
  falls back to `do_eval`, so the default-dict vivify / key-freeze /
  `KeyNotFoundEx` behavior is byte-for-byte unchanged (only the common
  present-key path is fast).

## Copy-on-write containers

Strings, arrays, and dicts are reference-counted with value semantics preserved
via COW. The handle is **`intrusive_ptr<T>`** (`intrusiveptr.h`), not
`std::shared_ptr`: a single-threaded interpreter doesn't need shared_ptr's
two-word layout (object + separate control block) or its *atomic* refcount ops,
so the count lives in the pointee (which inherits `RefCounted`) and retain/
release are plain `++`/`--`. This is what keeps `SharedArrayObj`/`SharedStr` at
24 bytes (so `EvalValue` is 32 and the array element `LValue` is 48) and removes
the atomic-refcount churn from copy-heavy array/dict code. **Gotcha:**
`RefCounted`'s copy/move ctors reset the count to 0 — a cloned object owns a
fresh count, never the original's (else it would never be freed). `use_count()`
keeps shared_ptr's meaning (handles sharing the pointee), so the `> 1` COW tests
are unchanged.
**⛔ A COUNTED OBJECT IS FREED THROUGH `destroy_counted`, NEVER A BARE
`delete` (2026-10-12).** Freeing an object releases what it holds, so a
CHAIN - a linked list of class nodes, arrays or dicts nested 100k deep,
a `box` of a struct holding the next box - was freed by RECURSION, a few
C++ frames per link: a 20000-node list overflowed a debug build's stack
and a 1M-deep one a release build's (RULE 1: a SIGSEGV), wherever its
head was dropped, program exit included. `intrusive_ptr::destroy` and
`sobj_release` (the flat class array's raw counts) call
`destroy_counted` (intrusiveptr.h): up to `DESTROY_MAX_DEPTH` (32)
deletions nest as before, a deeper one is QUEUED, and the outermost one
empties the queue before it returns - the recursion is bounded, the
order of destruction changes, and nothing else does (no destructor runs
program code). A new place that drops a count to 0 by hand must call it
too. The depth rule is ONE non-template function (`destroy_any`, fed a
typed `destroy_delete<T>`): a branch in the template is a coverage
element per counted type, and no program queues a string. Nets: the
`release:` `-rt` case (200 deep, the coverage unit) and
`tests/functional/92_long_chain_release.my` (watched failing:
ASan stack-overflow with `destroy` back to `delete`). The VALUE walks
(print, `==`, hash, the deep copies, the `.myv` codec) still recurse
per level of a deep value - a separate open item.

- **`SharedStr`** (`sharedstr.h`): an `intrusive_ptr<StrObj{string}>` plus an
  `off`/`len` WINDOW (StrObj just wraps the string so it can carry the count).
  Copies are forbidden (`= delete`), only moves — enforcing the
  no-accidental-copy intent.
  **THE WINDOW MODEL (2026-08-06):** EVERY SharedStr is a window over a
  shared, APPEND-ONLY buffer — what a slice always was; a "full" string is
  just the window that covers the whole buffer. Because the buffer only ever
  GROWS (the one in-place mutation is `TypeStr::append`), a window taken at
  any moment keeps denoting the same characters forever — that single fact is
  the entire soundness argument, and it is what gives strings their
  documented VALUE semantics with **no copy-on-write clone at all**: after
  `var b = a; a += "!"`, `a`'s window grew and `b`'s did not, so `b` still
  reads "hi" while sharing the buffer. Three things to preserve: `len` is
  AUTHORITATIVE for both forms (so `size()` is a field read, not a load
  through `obj`); `append` may grow in place ONLY when `owns_whole_buffer()`
  (this window ends where the buffer ends — otherwise it would swallow the
  bytes past a PREFIX window, so it rebuilds); and `after_inplace_append()`
  must BOTH resync `len` AND drop `obj->hash_valid`, because the StrObj's
  cached hash is the hash of the WHOLE buffer — without that, a string used as
  a dict key and then appended to lands under a stale hash and becomes
  findable by NO key while still printing and comparing equal.
  Before this, `append` grew the shared string with NO test, so an alias, a
  bound parameter, an array element and even `clone()` saw a later `+=`,
  contradicting the README. The naive fix (`use_count() == 1`) is WRONG and
  was measured: the compound path copies the value out of the slot first, so
  the count is never 1 and every append rebuilds — 28_str_concat **+18268%
  Ir**, O(n²).
- **`SharedArrayObj`** (`sharedarray.h`):
  `intrusive_ptr<SharedObject{ vec, registry of live slice handles }>` +
  `off`/`len`/`slice`/`group`. **⛔ A SLICE FOLLOWS PYTHON'S RULE
  (question 3, plans/open-language-questions.md, 2026-10-18): it is a NEW
  array when TAKEN, and every later copy of it - an assignment, an
  argument, an element stored or read back, a capture, a struct field - is
  the SAME array.** Internally it stays a lazy copy-on-write VIEW: every
  handle carries the window, and `group` names WHICH slice it is among the
  views of its storage (the copy constructor keeps it; a slice expression
  takes a fresh one, `new_slice_group`, renumbered densely before the
  per-storage counter would wrap). The storage's registry is keyed by
  group, so a write through ANY handle - `materialize_slice()` - finds its
  siblings and reseats the whole group onto ONE fresh copy, and a write to
  the storage - `clone_aliased_slices(idx)` - materializes each
  overlapping group once. Four rules a new site must keep: **a write
  through a slice calls `materialize_slice()`, never
  `clone_internal_vec()`** (that one copies THIS handle only - `clone()`
  and building a fresh array from a handle; used for a write it gives the
  writer a private copy, the pre-2026-10-18 rule); **an op that changes a
  slice's window acts on the whole group** (pop/erase used to narrow one
  handle's window - they materialize now); **an empty slice is a fresh
  group** (`arr_empty_slice`), never the shared `empty_arr`, whose copies
  would all be ONE array; and **a raw bit-copy of a slice handle is
  forbidden** (#94's borrow declines it) - an unregistered handle is not
  moved by a materialization. A foreach over a slice marks -1 and checks
  for a shift only once the slice was materialized under it
  (`fe_shifted`; the JIT's inline ArrEpochCheck tests the slice byte).
  Net: `tests/functional/96_slice_alias.my`, the `slice:` `-rt` cases and
  `slice_group_identity`. A slice registers itself in its storage's
  registry (and unregisters on
  move/destroy — **and on `operator=`**: a copy/move *assign* into a
  slice-holding value must first `slices.erase(this)` from its OLD `shobj`, or
  that set keeps a **dangling pointer** to a value that now holds a different
  array — the dtor did this but the two assign operators used not to. A
  tree-walker temporary is torn down via the dtor, which masked it; a **VM frame
  slot** holding a slice and then *overwritten* (slot reuse) hits the assign
  path and freed the memory, so the stale registration became a genuine
  use-after-free — UBSan-caught during an array COW). Writing through an
  array-element `LValue`
  (`LValue::write_target` in `eval.cpp`)
  triggers COW: if the container is a slice, or is aliased (`use_count > 1` /
  has live slices), it is
  cloned first so the write doesn't bleed across logically-distinct arrays.
  **Length invariant:** for a *non-slice*, `len` is only the size at
  construction and goes stale once `+=`/`append`/`insert`/... grow the vector in
  place — a non-slice reports its length via `size()` (= `vec.size()`), and
  `offset()`/`size()` are the only correct way to read its range. (Bug to avoid:
  `clone_internal_vec` must use `offset()`/`size()`, not the raw `off`/`len`, or
  it truncates a grown array. `clone_aliased_slices` therefore clones each slice
  while its `slice` flag is still set, so `offset()`/`size()` report the slice
  range.)
- **Flat STRING storage (`Storage::strs`, top-10 #7)** - a
  `vector<SharedStr>` (24B handles vs 48B LValues), following the STRUCT
  model, NOT the scalar one: VALUE-driven creation (`split()`/
  `splitlines()` always; a string dict's `keys()`/`values()` under a
  dflt hint; plain literals stay general), and any cold/unhandled op
  AUTO-PROMOTES via `get_vec()` - a non-string element write PROMOTES
  (flat_store_core stores a plain str flat, anything else promotes +
  defers to the general path; `TypeArr::subscript` promotes on
  for_write THROUGH THE ORIGINAL LVALUE - promoting the RValue() temp
  freed the fresh vector with it, an ASan-caught UAF). `array<str>`
  destinations get NO ArrHint (dflt - the value keeps its storage; the
  old forced `general` would general-ify a baked flat literal).
  `array_storage()` reports `"str"`. Fast paths: arr_elem_at/boxed,
  join (direct SharedStr reads), foreach (a tree-walker do_iter branch
  + the VM LoadElemValue strs arm), clone/const-clone stay flat
  (strings are immutable - a handle copy IS the deep copy); sum/min/max
  walk a `general_copy()` (the caller keeps flat; min/max's old
  `!= general` guard mis-read the union for strs AND structs - a
  latent pre-existing struct-array InternalError, fixed the same way).
  **⛔ A PROMOTION IS IN PLACE, ON THE SHARED STORAGE (#53b,
  2026-09-25).** It used to RESEAT the handle it ran on, so a cold op
  through one variable left every alias on the old storage: `var f =
  e; pop(f)` shrank f and not e, breaking "assignment aliases" for
  exactly the two flat kinds that promote. A SLICE handle is
  materialized first (every handle of the slice), then promoted in
  place like any array. A READ-only general walk
  must use `general_copy()`, never `get_vec()` on a handle copy - the
  copy shares the storage, so it would promote the caller's array.

- **Flat CLASS storage (`Storage::objs`, plans/class-and-box.md step 2)**
  - `ovec_type` (sharedarray.h), a vector of `StructObject *`, each
  non-null entry an OWNED count (null is `none`): 8 bytes per element of
  an `array<C>` / `array<C?>` of a class. sharedarray.h cannot see
  `StructObject` complete, so the count moves through the out-of-line
  `sobj_retain` / `sobj_release` (types/arr.cpp.h); `obj_elem_value` /
  `obj_elem_ptr` / `is_obj_elem` (structtype.h) convert an element to a
  value and back. The strs model again: creation is TYPE-driven
  (`ArrHint::flat_c`, set_array_repr_hint) and VALUE-driven for a
  literal of class instances (`build_array_from_values` mode 6 - so a
  constant's array is flat, built before inference); any class instance
  or `none` fits, anything else PROMOTES in place, and every op without a
  flat arm promotes through `get_vec()`. Flat arms: arr_elem_at/boxed,
  flat_store_core, append (arr_push_value), pop, reverse, clone,
  clone_to_mutable / make_const_clone (each element through the walk, so
  a constant's instances are frozen in place), the `.myv` array record
  (v34's `objs` kind) and the cycle guard's `cyc_any_child` (the array
  itself is not keyed: a cycle through it passes through a keyed class
  instance). An element is READ as a value (no LValue), so a store
  THROUGH it (`a[i].v = 5`) is rooted by the instance itself: a class
  instance read as a value is a location (`store_rooted` in the
  tree-walker, `vm_member_lvalue_ref` and the chain store's final member
  step in the VM) - `CannotChangeConstEx` for a constant's. The JIT's
  boxed-element READ tier has an arm for it (class step 4: retain the
  object, store the pointer and the `t_struct` tag; a null entry
  declines); the other element tiers decline the kind to their helpers.
  `array_storage()` reports `"class"`.

- **Flat (unboxed) int/float/bool storage.** `SharedObject` carries a `Storage
  kind` (`general`/`ints`/`floats`/`bools`) and an **anonymous union** of `vec`
  (the `vector<LValue>`, 48-byte slots), `ivec` (`vector<int_type>`), `fvec`
  (`vector<float_type>`), and `bvec` (`vector<unsigned char>`, **one byte** per
  element) — the flat members are unboxed, so a homogeneous int/float array
  moves ~6× less memory in bulk ops and a bool array ~48× less. A `union`
  member can't have non-trivial ctors/dtors, so `SharedObject` placement-news
  the live member per kind and the dtor switches on `kind`.
  **Representation is type-driven and fixed at creation — there is NO runtime
  promotion** (`promote_to_general` was deleted). **The one change of kind
  is the other way (rule 4, 2026-11-27): an UNTYPED general array - one
  only `dyn` reached - that takes an `array<int>`/`array<float>`/
  `array<bool>` type as it enters a typed place becomes flat in place
  (`flatten_general`, called by `adopt_detach`).** So a GENERAL array's
  kind is not stable: a walk over one that may run program code must read
  the kind per element (`vm_arr_elem`, `arr_elem_at`), never hold its
  `get_vec()` across the call (sort's guard checks the kind per
  comparison). An array-producing node is
  built flat **iff** the inferencer proved its *destination* is
  `array<int>`/`array<float>`/`array<bool>`; a destination that is `array<dyn>`
  (or any other element type) is built **general from the start**. The
  inferencer's
  `set_array_repr_hint` (in `annotate_hints`, runs on `a = <rvalue>` decls and
  assigns) stamps an **`ArrHint`** (`syntax.h`: `dflt`/`general`/`flat_i`/
  `flat_f`/`flat_b`) on the rvalue — on a
  `range()`/`array()`/`make_array()`/`keys()`/`values()` call's args `ExprList`,
  or directly on an array literal / folded `LiteralObj`. A
  `dyn`-typed destination (`var dyn d = [1,2,3]`) also gets `general`, so
  declaring `dyn` builds a polymorphic array from the start (else a later
  `d[0]="x"` would wrongly hit the flat-array error on an already-`dyn` var).
  Creators honor it: `range`, `builtin_array` (1-arg `flat_i`/`flat_f`/`flat_b`
  → flat `0`/`0.0`/`false` fill, replacing the old `array(N)` rewrite;
  `general` → general; any other element type the call's `ctype` names
  is filled with its ZERO VALUE, a fresh one per element -
  `annot_zero_value` (types/fit.cpp.h), the run-time twin of the
  parser's `T x;` zero code, which the inferencer also asks, at the
  call, to refuse an element type with none: choice 6,
  plans/strict-container-types.md),
  `make_array`, `keys`/`values` (`dict_extract` — a scalar dict's keys/values
  build a flat `array<int>/<float>/<bool>` straight from the dict, no
  per-element boxing; the big win for `keys()`/`values()` of a large dict, and
  why `bench/27_dict_keys_values` beats CPython — the bound form
  `var k = keys(d)` takes the variable's hint (`set_array_repr_hint`), and
  since rule 4 (2026-11-21, plans/strict-container-types.md) every other
  position - an argument, a result, a field, an element - takes the hint
  of the type the call has there (`stamp_ctypes`), so an `array<int>` is
  flat wherever it is made; an inline `keys(d)` was general),
  `LiteralArray::do_eval`, and - for a value baked at parse time, a
  `LiteralObj` - the compiler itself: it REBUILDS the baked value in the
  hinted storage (`widen_baked_value`, from `set_array_repr_hint`, the
  parser's `stamp_literal_annot` and `stamp_literal_repr`), so
  `LiteralObj::do_eval` / LoadLiteralObjV convert nothing and the `.myv`
  literal pool carries no hint (v41). **⛔ A folded value takes the hint only where
  its UNFOLDED node would (#97, 2026-10-24):** `LiteralObj::takes_hint`
  (set by `cse_materialize` from the node it replaces: a container literal,
  or a call to one of `builtin_takes_arr_hint`'s builtins - the one list,
  shared with the inferencer's stamp). `set_array_repr_hint` and the
  parser's `stamp_literal_annot` stamp a LiteralObj only when it is set -
  they stamped every one, so a folded `clone(K)` / `sort(K)` / `a + b`
  bound to a `dyn` variable was general where `-nc` kept it flat, and a
  write the program refused under `-nc` succeeded. **And where it takes
  the hint, the value is REBUILT in that storage (2026-11-11)** - the
  parse folded it with no destination, and the run-time conversion this
  replaced handled only an EMPTY array for a flat hint, so a folded
  `var v = values({"a": 1})` stayed general where `-nc` built it flat:
  the same RULE 2 difference in the other direction
  (`tests/functional/109_folded_builtin_storage.my`). A new pass that
  stamps a baked value's hint must rebuild the value too; nothing
  converts it later.
  The fixpoint propagates the destination type through direct aliases
  (`var b = a`), so they agree. Value-driven flat (`dflt`) is the fallback for
  contexts the hint doesn't cover. The flat fast paths (each branches on
  `skind()`, reads `flat_ints()`/`flat_floats()`/`flat_bools()`/`arr_elem_at`
  directly, never
  promotes): `sum`/`reverse`/`sort` (comparator and not — `comparator_heapsort`
  is templated over the element vector)/`min`/`max`/`append`/`pop`/`top`/`find`/
  `erase`/`insert`/`map`/`filter`/`foreach`/`intptr`/`dict`(from pairs)/`join`/
  `writelines`, `TypeArr::{subscript (rvalue read), to_string, eq, add}`,
  `Subscript::eval_int`/`eval_float`, the array-spread reads
  (idlist/`foreach`-tuple, via `arr_elem_boxed`), and the flat subscript-store
  (`subscript_store` -> `flat_store_core`, `eval.cpp`: `a[i] = v` /
  `a[i] OP= v` writes the scalar straight into the flat vector). ⛔ A STORE
  EVALUATES ITS BASE AND KEY ONCE, LEFT TO RIGHT, AND STORES TO WHAT THEY
  NAMED (2026-10-05): this path was gated on a side-effect-free lvalue chain
  (`no_side_effects`), and an impure one (`a[f()][0] += 1`) fell to the
  general path, which evaluated the lvalue AGAIN and found no `LValue` in a
  flat element - NotLValueEx in the tree-walker while the VM stored it. The
  VM's inc-dec chain mirrored the gate (`allow_flat`/`allow_pod`, gone in
  myv v27). `member_store` is the POD-field twin.
  `arr_elem_at`/`arr_elem_boxed` box a flat bool
  element as a real `bool`; `sum` of an `array<bool>` returns an int (counts the
  trues). `clone_internal_vec`, `make_const_clone`, and
  `clone_to_mutable` are kind-aware so clone/COW/const keep flat. `size()` is
  kind-aware. **`get_vec()`/`get_view()` are general-only** — they throw
  `InternalErrorEx` on a flat array (an invariant tripwire, not a promotion);
  every caller either guarantees general or reads flat directly. **The
  dyn-launder error:** the only way a flat (statically-typed) array can be asked
  to hold a non-fitting element is by laundering it through a `dyn` alias and
  mutating it (`var dyn d = int_array; append(d, "x")` / `d[0]="x"` / `insert`).
  Since the storage stays int-typed and an alias-affecting write can't change
  its representation without promotion, that **throws a `TypeErrorEx`** (message
  `flat_array_violation_msg`) — declare the array `dyn` from the start, or
  promote an existing one with a cast, **`cast<array<dyn>>(a)`** (a fresh
  general copy, typed `array<dyn>`, usable in any position - see THE CAST
  below; `clone`/`deepclone` deliberately preserve the layout). `runtime()`
  does *not* promote — it only relabels the static type, not the storage.
  `array_storage(a)` reports the element-type name
  `"int"`/`"float"`/`"bool"`/`"struct"`/`"general"` (tests pin it). **Gotcha:**
  any pass that
  inspects a const array's element type must read from `skind()`, not
  `get_view()`/`get_vec()` (now they'd throw on flat anyway). `array()` is a
  **non-const** builtin (never folds to a baked literal, so `array(N)` is always
  a runtime call the hint reaches, and a huge `array(1000000)` isn't baked). See
  `plans/archived/typed-arrays.md` (approach B) and
  `plans/archived/type-driven-specialization.md`.
- **`DictObject`** (`shareddict.h`): the value handle is
  `intrusive_ptr<DictObject>` (the object inherits `RefCounted`); the map is
  an **`OrderedHashMap<EvalValue, LValue>`** (`orderedmap.h`) inside it — an
  O(1) chained hashmap keyed by `std::hash<EvalValue>` (→
  `EvalValue::hash()` → `Type::hash`) and `EvalValue::operator==`, whose
  entries also form a list in **INSERTION ORDER** (#50, maintainer
  2026-10-12): every walk over a dict - foreach, `keys`, printing, a copy,
  the `.myv` writer - visits that list, so the order is the PROGRAM's,
  identical in every engine, standard library and image (a
  `std::unordered_map`'s order was libstdc++'s or libc++'s, and a rebuilt
  map - a deep copy, a load - came out differently, so a folded dict and
  the same dict built at run time printed in two orders). A store over an
  existing key keeps its place; an erased key inserted again goes last; `==`
  and `hash` ignore the order. The node never moves until erased (held
  `LValue*`s rely on it), its hash is cached (a copy hashes nothing), and
  the equality test keeps libstdc++'s argument order (the looked-up key on
  the left).
- **⛔ A CONTAINER CARRIES ITS OWN TYPE (Q2, plans/typed-containers.md,
  increment 1, 2026-11-17).** `SharedObject::ctype` / `DictObject::ctype`:
  the type an array or a dict was MADE with, an interned `TypeAnnot`
  (`annot_intern`, structtype.h; equal types are one pointer, so comparing
  them is a pointer compare), or null (UNTYPED). The compiler stamps
  every node that makes one (`Construct::ctype`, copied by
  `copy_base_fields`): a literal gets the type `stamp_literal_coerce`
  builds it for (a fixed place's, the variable it is assigned to - which
  `set_array_repr_hint` now gives an inferred variable too - its parent
  literal's element type, else its own), `array<dyn>` / `dict<dyn,dyn>` in
  a place declared `dyn`; a container-building builtin gets it through
  `ArgLocs::ctype` (`builtin_builds_container`, and the `ctyped_*`
  wrappers at registration, so every engine stamps alike); a baked
  mutable value is restamped (`ctype_restamp`, copied when another node
  already typed the shared value) - ONLY when it stands for a node that
  types its container by its place, a literal, such a builtin's call or
  an array sum (`LiteralObj::typed_by_place`, the parser's
  `node_typed_by_place`, `takes_hint`'s twin). A folded USER function's
  result keeps the type its function made it with, as the unfolded call
  does: restamped by a `dyn` place, it accepted a store `-nc` refused
  (RULE 2, `tests/functional/125`). So does a folded COPY - `clone`,
  `reverse`, `sort`, `rev_sort` (`builtin_copies_container`): run, it
  copies its source's type, which a call's type cannot overwrite; folded,
  its source had none yet, and restamped it took the place's
  (`tests/functional/138`). Any OTHER mutable container a bake
  would hold untyped - an element or a field of a literal, `get!` of
  one: typed where its literal was made, which the value no longer says
  - is not baked at all (`bake_untypable`, parser.cpp; a deferred fold
  keeps it as a witness), so it runs as it does unfolded. UNTYPED: a
  constant's (read-only - no store can change it), an empty literal
  nothing filled, and a literal a fit check examines where it lands or
  whose place's type is unknown here
  (an indirect call's argument, a store into a `dyn` container) - it is
  meant to take its type there (increment 3). Copies keep the type
  (`clone_internal_vec`, the dict's copy constructor, the mutable and
  const clones); an empty slice of a typed array is a fresh array of its
  type. Two walks set it (`stamp_ctype_rec`): the top only for a
  literal (what it holds is not its to type), and along the annotation
  for a builtin's result and a baked value - a container nested under a
  `dyn` element stays UNTYPED in both (only `dyn` reaches it, and it keeps
  the storage its own values gave it; `stamp_literal_coerce` leaves a
  literal nested there untyped too, and `literal_fits` lets any literal
  fit a `dyn` place, so `array<dyn> a = [[1]]` takes its declared type
  under `-nc` as it does folded). A literal written for a `dyn` VARIABLE
  is dynamic, so the literals written in it are untyped too
  (`stamp_ctypes`, the `ctype_dyn_place` arm) - they took their own type
  unfolded, and `var dyn d = [[1, none]]; d[0][0] = "s"` stored folded
  and was refused under `-nc` (`tests/functional/138`). The VM's
  MakeArrayV / MakeDictV / MapFilterV / StampTypeV name theirs by a
  ref into `Chunk::ctypes` in `target2`; MakeStructArrayV derives
  `array<P>` from its def. `a + b`
  on arrays copies `a` UNTYPED (`ctype_sum_copy`) and the sum takes its
  static type after the append (StampTypeV, the tree-walker's Expr04),
  so what `b` appends is not checked against `a`'s narrower type - and,
  since nothing else holds that copy, it may change STORAGE when `b`'s
  elements do not fit it (`[1] + [1.5]` is float storage, `arr_sum_join`).
  The copy is named by `g_arr_sum_copy` for the duration of one `+`
  (`ArrSumScope`, at the three places that make it: Expr04's
  `num_binop_loc(..., sum)`, BinOpV, `jit_boxed_binop`); an array a NAME
  holds keeps its storage - a reference count cannot tell the two apart,
  since the engines differ on whether a compound store copies the slot.
  `.myv` v43 stores all of it. **A new place that makes a container
  must stamp it**, or it is untyped where the static type says
  otherwise; `tests/int/126_container_types.my` prints the type every
  creation shape gets under every engine.
  **⛔ INCREMENT 2: A STORE THROUGH `dyn` CHECKS THE CONTAINER'S OWN
  TYPE.** The inferencer marks a store whose place type is `dyn` or not
  known (`Construct::ct_store` on the lvalue node; on an append / push /
  insert's args, and on any call through a function value, read through
  `ArgLocs::ct_store`); codegen carries it as `Instr::ct_checked`
  (opflags 0x80 on StoreElemValue, DictStore, StoreElem2V,
  StoreElemChainV and StoreLValueChainV, ML_CHECKed per family), the JIT
  helpers as `STORE_WORD_CHECKED` in their operator word. The check is
  ONE function, `ct_fit` (types/fit.cpp.h): convert as a typed store does
  (int into float), then `value_fits`. A plain `=` is checked BEFORE the
  element is reached (`ct_store_pre` - a dict's auto-vivified key must
  not stay behind a refusal), a compound's result at the write (`ct_rmw`,
  `flat_store_core`'s `ct`). Two checks need no mark, because every
  engine runs the same C++ for them: a NEW dict key is checked wherever
  it is inserted (`ct_fit_key` - a default dict's read inserts too), and
  `TypeArr::add` (`+=`) checks and converts each element against the
  array's own type. The JIT's inline element-store tier keeps a checked
  store inline only for an untyped or the canonical `array<dyn>`
  (`annot_dyn_array()`, one pointer compare - JD_storev_ctype), so
  `array<dyn>` code stays fast; the nested-store tier hands a checked
  store to its helper. Statically checked stores pay nothing. **A new
  store path must take the mark** (and a new in-place builtin that
  stores a value, the ArgLocs check), or a `dyn` name writes a misfit
  into a typed container again;
  `tests/functional/125_container_type_stores.my` stores every form
  through `dyn`, refused and fitting.
  **⛔ INCREMENT 3: A CONTAINER ENTERS A TYPED PLACE BY ITS OWN TYPE
  (decision A, made EXACT by rule 1 - plans/strict-container-types.md).**
  `fits` (types/fit.cpp.h) checks a TYPED, mutable container by its
  ctype (`ct_enters`): every component the place types must be the
  container's exactly (`ct_exact`: `dyn` is a type of its own, the `?`
  included; only a component the place leaves out - a generic `array` -
  matches any). An UNTYPED
  one is checked by what it holds, and a read-only one too. Every place
  a value ENTERS calls **`value_enters`** (value_fits, then
  `fit_adopt`: an untyped mutable container that fits TAKES the place's
  type, along the annotation, stamp_ctype; first `adopt_detach` makes
  a slice among them an ordinary array - its whole group - and gives
  the live slices of an array their own copies, since the type is kept
  on the storage a slice shares and a slice is an array of its own; a
  GENERIC component - `array<array>`'s element - types nothing,
  `ctype_names`, since it checks no store) - the binds (`bind_param`,
  `bind_fault`), the struct fields, `check_fit[_loc]` (CheckFitV and
  every FitSpec store) and `ct_fit` / `ct_fit_key`. **A new entry site
  calls value_enters, never value_fits**, or an untyped container
  stays untyped while a typed path reaches it, and a store through a
  `dyn` alias then writes past the place's type. `fit_needed` counts an
  UNFILLED component (`[]` nothing wrote) for the same reason: that
  container is untyped, and the check is where it takes its type.
  **⛔ #80: A TYPE KNOWN IN PART IS CARRIED IN PART (maintainer,
  2026-11-23).** A container with ANY unfilled component used to be made
  untyped, so `var d = dict(0); var dyn e = d; e["k"] = "s";` put a
  string among the int values of a `dict<dyn,int>` unchecked (RULE 1).
  `ctype_of` now marks each unfilled component with the `none` kind
  (`fit_annot_of(t, marks)`; `annot_unfilled`, `annot_partial`) and
  returns null only when the container's OWN components are all
  unfilled (`ctype_names` agrees, so no stamp makes such a type), or
  when the type nests deeper than an image can store (`ANNOT_MAX_DEPTH`:
  `var a = []; ... a = [a];` is typed ~1000 levels deep, an unfilled
  part at the bottom - driver_checks' image round trip refused it). An
  unfilled part takes anything (`fits`, `fits_elems`, `ct_exact` treat
  it as a wildcard, on either side); a container with one enters a typed
  place by its filled parts AND by what it holds (`fits` walks it like
  an untyped one), and `fit_adopt` / `stamp_ctype_rec` MERGE the place's
  type into it (`annot_merge`, which keeps the parts the place leaves
  unfilled) - a stamp refines a partial type, never replaces a full one.
  A side effect the README already promised: `array(n)` of an
  `array<array<none>>` fills with `[]`, where it filled with `none`.
  `.myv` v48. `tests/functional/146_partial_container_type.my`.
  `tests/functional/126_container_entry.my`.
  **⛔ RULE 1 (strict-container-types.md increment 3): THE STATIC SIDE IS
  EXACT TOO.** `static_type_elem_compat` (statictype.cpp) matches a
  component only by equality (an UNFILLED one - `none` - matches any),
  so no implicit conversion between container types is assignable. What
  keeps ordinary programs compiling is that a container-making
  expression is typed for its place: a literal, a builtin's new
  container (`literal_into` / `fresh_fits` - a non-opt `dyn` component
  fits, the place's fit check examines it; a `dyn?` one only a nullable
  component), each element literal a multi-assignment unpacks
  (`idlist_elem_types`' `into`). An element contribution to an INFERRED
  container keeps a numeric element type when the value is a `dyn`
  (`TypeSym::round_elem_dyn`, the element twin of `coerces_dyn`) and
  makes the element nullable when the value is an explicit `none`
  (choice 7, its bits 4 / 8). A container a NAME may hold must have its
  variable's exact type (`check_alias_exact`, the check pass;
  `new_container_expr` decides what is new - not `sort` / `rev_sort` /
  `reverse`, which return their argument). A typed literal's element
  widening is CHECKED at run time in every engine (`literal_elem_widen`,
  the VM's CoerceNumV): a `dyn` element that does not fit refuses while
  the literal is built - except at compile time, where no element is a
  `dyn` and a misfit is inference's to report. And a template is
  instantiated only for a signature settled all the way down
  (`has_unknown`), since an `array<?>` instance refuses what its
  argument settles to; for that a literal with an unsettled element is
  itself unsettled (the join would drop the element).
- **Universal `hash()` (deep, by value).** `Type::hash` returns `size_t`; the
  base throws, the leaves (`int`/`bool`/`float`/`str`) hash directly, and
  `none` + the containers/structs hash deeply (`hashing.h` combiners,
  `#include`d into `types.cpp`): **`hash_combine`** (a SplitMix64-avalanche
  fold, order-DEPENDENT) for sequences — `TypeArr::hash` over `arr_elem_at`
  elements,
  `TypeStruct::hash` over fields in declaration order (salted with the def
  pointer so distinct struct types differ; field-wise via `pod_get`, consistent
  with `eq` for POD and boxed) — and **`hash_unordered`** (a commutative
  SplitMix64-avalanche sum, NOT a weak xor) for `TypeDict::hash`, so two equal
  dicts hash equal regardless of insertion order. `hash(none)` is a constant
  (`none` is now hashable — a deliberate spec change from the old throw). The
  scalar `hash()` builtin (`builtins/generic.cpp.h`) is unchanged and folds at
  compile time. **String hashes are cached** on `StrObj`
  (`mutable hash_cache`/`hash_valid`, computed lazily — strings are immutable),
  so repeated string-key probes don't recompute; a *slice* hashes its sub-view
  on demand. A value that CONTAINS ITSELF hashes too: a back edge hashes as
  its depth on the walk (`cyc_backedge_hash`), the one choice consistent
  with `==`'s shape rule - see THE CYCLE GUARD below. A value with no cycle
  hashes exactly as it did before the guard (pinned by an `-rt` case).
- **Flat-scalar arrays cache their hash incrementally** (`SharedObject::
  hash_cache`/`hash_valid`). `TypeArr::hash` returns the cache when valid;
  `append` **maintains** it in O(1) (`arr_append_maintain_hash` — an append is
  one more `hash_combine` step), and every other mutation **invalidates** it
  (`invalidate_hash` at `pop`/`insert`/`erase`/`sort`/`reverse`/`+=`, the flat
  element store, and `LValue::write_target`). Caching is restricted to a non-slice
  **int/float/bool** array (`hash_cacheable`): its elements are scalars, so the
  only way to change its hash is a mutation OF that array, all of which are
  instrumented. A **general/struct** array is *not* cached — a nested mutation
  (`a[i][j]=v`, a struct field, replacing an element) changes the outer array's
  hash with no back-pointer to invalidate it — so it recomputes on demand
  (correct, just not O(1)). A COW clone is a fresh object (the `SharedObject`
  copy ctor is deleted) → starts invalid → recomputes; a read-only array never
  mutates, so its cache, once set, is valid forever (the frozen-flat-key fast
  path). The per-path safety net is `hash(a) == hash(deepclone(a))` after each
  mutation (a stale cache fails it loudly). (An order-dependent removable hash —
  polynomial / Rabin-Karp — could also make `a[i]=v` O(1), but it weakens the
  hash, taxes the write path, and still can't do O(1) insert/erase; rejected for
  B. See `plans/archived/hash-and-dict.md`.)
- **Any-type dict keys, frozen on insert.** Because `hash` is total, an array/
  dict/struct/`none` can be a key. A key would corrupt the map if mutated after
  insertion (its hash would change, leaving it in the wrong bucket — COW does
  NOT protect a stored key), so every insert site (`TypeDict::subscript`'s two
  `emplace`s, `LiteralDict::do_eval`, `builtin_dict`-from-pairs) stores
  **`make_const_clone(key)`** — a deep read-only freeze. Scalars/strings are
  returned as-is (cheap); only a container key pays a one-time clone.
  `MemberExpr` keys are interned strings (already immutable), so they need no
  freeze. See `plans/archived/hash-and-dict.md`.
- **Deep-const read-only flag.** Both `SharedObject` (arrays) and `DictObject`
  carry a `readonly` bool (`is_readonly()`/`set_readonly()`). It backs `const`
  values: `make_const_clone()` (`eval.cpp`) sets it on every array/dict in the
  value, recursively, so `const` is *deep* read-only. The flag lives on the
  shared object, so it travels with every alias and slice; `clone()` builds a
  fresh object and is therefore always mutable (`TypeDict::clone` clears it
  explicitly; `TypeArr::clone` gets a new `SharedObject` for free). Write paths
  check it: `TypeArr::subscript`, `TypeDict::subscript` and `MemberExpr` return
  an *rvalue* (and don't auto-vivify) for a read-only container, so the
  element/member
  assignment fails with `NotLValueEx`; `TypeArr::add` (`+=`) and the mutating
  builtins (`append`/`pop`/`insert`/`erase`) throw `CannotChangeConstEx`;
  `sort()` clones instead of sorting in place. This is what makes a const
  immutable through a non-const alias (e.g. a function parameter) — parse-time
  read-folding alone didn't. (Aside: `builtin_sum`'s general path must seed its
  accumulator with a `clone()` of the first element, since `+=` mutates it in
  place — it would otherwise mutate, or be rejected on, a read-only argument.
  `builtin_sum` also has an all-int fast path that accumulates a raw `int_type`
  in a tight loop — skipping `num_bin_op`'s promotion check and the per-element
  virtual `TypeInt::add` — and falls back to the general loop at the first
  non-int element, so a mixed int/float array still promotes correctly.
  **An EMPTY sum is decided by the STATIC type (#48)**: it used to return
  `none` into a slot inference had proven numeric (RULE 1). The inferencer
  stamps the result kind on the call's args `arr_hint`
  (`stamp_sum_identity`: `flat_i` -> 0, `flat_f` -> 0.0 - the channel
  every engine and the `.myv` already carry into `ArgLocs`, and `sum`
  reads it for nothing else); unstamped, flat numeric STORAGE decides the
  same way, and anything else raises `InvalidArgumentEx`. Storage alone
  could not answer: `keys(d)` of an empty `dict<int,int>` was a GENERAL
  array inline (flat since rule 4, 2026-11-21 - the static stamp stays,
  since a `-nti` run's storage follows nothing). The seed is `sum_seed`, which also turns a one-term bool sum
  into the `int` its static type says.)
- **Getting a mutable copy of a const: `clone()` vs `deepclone()`.** Two helpers
  in `eval.cpp` make mutable copies (scalars/strings returned as-is):
  `make_mutable_clone` builds a fresh mutable *top* but **shares** any read-only
  sub-object as-is, while `make_deep_mutable_clone` copies every level and drops
  `readonly` (a fully independent writable value). `make_mutable_clone` backs
  the per-eval copy a `var`-bound materialized value needs, and its
  share-the-const behavior is what keeps **`clone()` shallow** (a const nested
  in the result stays read-only) and makes const-ness propagate into fresh
  literals (`var a = [y]` with `y` const keeps `a[0]` read-only). The `clone()`
  builtin is the type's own shallow `clone` (one level); `deepclone()` (a
  runtime builtin, `make_deep_mutable_clone`) is the deep one — the way to
  obtain a fully mutable version of a const. (`deepclone` is *not* a const
  builtin: it yields a mutable value that must be copied fresh per eval anyway,
  so folding it would only bloat the tree.)
- **⛔ EVERY RECURSIVE WALK OVER A VALUE GRAPH GOES THROUGH THE CYCLE GUARD,
  `cyclewalk.h` (2026-10-08; README *Values that contain themselves*;
  plans/reference-cycles.md Part A).** Arrays, dicts and class instances
  are references (and a struct's field may hold one), so a value can
  contain itself (`append(a, a)`, `n.next = n`), and every
  recursion over one - printing, `==`, `hash`, the deep copies, freezing a
  constant or a dict key, the compiler's walks over a constant's value, the
  `.myv` writer - overflowed the C stack on it (RULE 1: a SIGSEGV in a
  release build). **A NEW walk over an `EvalValue`'s children uses the same
  machinery, or it is that crash again.** What it gives you:
  - `cyc_key(v, k)` names a container that CAN hold a reference (a
    general-storage array by its storage and window, a dict, a class
    instance or box<P> with reference fields) and answers false for
    everything else - a flat array, a POD struct, a string, a scalar, a
    FUNCTION, which no walk enters (it prints `<function>`, compares by
    identity, is shared by every copy), and a struct VALUE. A value is
    walked THROUGH, never pushed: copy-on-write may share one object
    between two independent copies, so keyed by its address two equal
    copies printed, compared and hashed differently until a write split
    them (2026-10-09), and no cycle passes through a value alone. A walk
    that treats "not keyed" as "a leaf" must still descend into a struct
    value (`cyc_reaches_cycle` does). Push only what it keys; a missed
    container is the crash, a keyed flat array is wasted work.
  - `CycStack` + the RAII `CycGuard` (exception-safe: a throw mid-walk
    still pops) for a one-value walk; a container met while on the stack is
    a BACK EDGE, answered without entering it. A STACK, not a memo: a
    container shared at two places but not on the path is walked at each,
    as before (so a DAG is still copied twice).
  - the answers, one per walk kind: rendering writes `[...]` / `{...}` /
    `Name(...)` / `box(Name(...))` (`cyc_render()`, and the decompiler's
    own `Renderer::value`, coderender.cpp, with a local stack); `hash`
    hashes a back
    edge as its DEPTH, `cyc_backedge_hash` (`cyc_hash()`) - a CLASS
    instance hashes and compares by identity before any guard, entering
    no field, so no cycle passes through one there; `==` uses the PAIR
    stack,
    `cyc_eq()` - a back edge when the lhs is on it as an lhs or the rhs as
    an rhs, equal iff at the same depth, which is the one rule `hash` can
    agree with; the deep copies (`clone_to_mutable`,
    `make_const_clone_rec`) link a container met AGAIN to its one copy -
    a back edge to the copy in progress, and since question 10 (Python's
    deepcopy rule) any container already copied, flat arrays and boxes
    included, so the copy has the source's shape (`CycCopyStack` is a
    memo keyed by `cyc_copy_key`: an array's storage plus its slice
    group, never its window); the
    compiler's walks (`static_type_from_value`,
    `keep_in_value`, `cs_eval_value`, `reflect_typeof`,
    `collect_value_descs`) answer their TOP (`dyn`, the site's abstract
    object); the writer throws a MyvError.
  - the three stacks of the walks that run through `Type`'s virtuals are
    function-local statics. A walk that asks a NEW question in the middle
    of one - a dict looking a key up during `==`, hashing a container key
    during `hash` - must run it under `CycFreshScope`, or the key's own
    comparison reads the outer walk's stack.
  - `==`'s identity fast path (`a` compared with itself) answers "equal"
    without entering only while every pair on the stack is an identity
    pair, or when the container reaches no cycle
    (`CycPairStack::identity_ok`, memoized per top-level comparison).
    Anywhere else the answer would depend on where the walk started, `==`
    stops being transitive and `hash` cannot agree with it - `clone(a) != a`
    for a ring `a` is the documented consequence. The search is the one
    real cost of the guard (two arrays sharing a 401-container sub-array:
    3k -> 91k Ir per `==`); the plan file's cost table has the rest. A dict compares each
    value under `CycFlip`, keeping the operand ORDER unordered_map's
    `operator==` always used (other's value on the left), which a builtin
    exception value's missing `eq` makes observable.
  **LEAKS.** Reference counting cannot free a cycle, and LeakSanitizer and
  the INT census report one, which is correct for a cycle the PROGRAM
  built: a test breaks its cycles before it ends (pop / erase) and says so
  in its header. A cycle NO program can break - a frozen one (a cyclic
  constant, a cyclic dict key) and a compile-time bake - is kept by
  `cyc_keep_until_exit` and emptied by `cyc_release_kept`, which the first
  keep registers with `atexit`: it runs after `main` and before the census
  and LeakSanitizer read the heap (LIFO; a keep before the census mark is
  in its baseline instead). **It runs after the VmProgram or the AST has
  freed every struct DEF**, so its walk (`exit_key` / `exit_children`)
  reads no def: through `cyc_key` it read `is_pod()` of freed memory for
  any kept cycle reaching a struct - a heap-use-after-free at exit in
  every engine (2026-10-09). `DictObject::release_at_exit` exists for that
  drain only. This is a stopgap until plans/reference-cycles.md part B
  (reclaiming cycles) is designed - never a way to make a test pass.
  Nets: `tests/functional/83_cyclic_values.my`, the `cycle:` `-rt` cases
  (one pins a non-cyclic value's hash to the pre-guard binary's numbers),
  the `repl:` echo case, `myv_cyclic_const_refused` and `driver_checks`;
  each guard was watched failing with its back-edge check removed (the
  plan file has the table).
- The non-const `intptr(symbol)` builtin exposes the underlying object pointer;
  the test suite uses it
  to assert exactly when two slices do/don't share storage. If you change COW
  logic, those tests are
  your spec.

## Custom struct types

User-defined value types (`struct Point { int x; int y; }`). Full design +
phasing: `plans/archived/structs.md`. **Status: complete (all 8
phases)** — decl,
construction, field/const access, inference, const-folding, COW; the POD
C-layout; nested (recursive) POD; flat `array<PodStruct>` storage; M8-style
*direct* (unboxed) field access; and construct-in-place append. A flat struct
array is now both a memory/cache win and array<int>-speed on field ACCESS
(`a[i].x` reads straight from the bytes, within ~6% of `array<int>`'s `a[i]`).
Construction stays more expensive than an inline int (a struct is an object),
but the per-element `StructObject` allocation is gone (build overhead
2.47x→1.76x vs `array<int>`; `bench/58_structs` ~26x→~21x CPython).

- **POD vs boxed storage** (`StructTypeDef::compute_layout`, run by the parser).
  A struct is **POD** iff every field is a non-opt scalar (`bool`/`int`/`float`)
  **or a non-opt POD struct** (embedded *inline*, recursively); it then has a
  native C byte layout (`pod_field_metrics` assigns offsets with our own fixed
  alignment rules — `pod_field_size`/`align` in `structtype.h`, the one place an
  arch assumption lives, depending only on `sizeof(int_type)`). Any ref/opt/
  boxed-struct field makes it **boxed** (a `vector<LValue>` slot array). A
  nested struct field embeds inline only if its type was *declared before* this
  one (resolved via `const_ctx` in the parser → `FieldDef::struct_def`); a
  forward/self reference to a **non-recursive** type stays a boxed pointer.
- **Recursive-struct rejection** (`check_struct_no_recursion`, parser, run
  before `compute_layout`). A **non-opt** struct field whose type — directly or
  transitively through other non-opt struct fields — contains the struct itself
  is a compile error (`SyntaxErrorEx`, "box it as `dyn? <name>`"): such a value
  can never be constructed (infinite nesting; and inlined, infinite size). The
  field-reference graph among earlier structs is a DAG (inline only goes
  backward), so the only back-edge that can close a cycle is a forward/self
  reference to the struct being declared — detected by a DFS over non-opt struct
  fields (`struct_field_target` resolves each edge by `struct_def`, the
  root's own name, or a `const_ctx` lookup for an intermediate forward ref). An
  **`opt`** field (e.g. `dyn? next`) breaks the cycle (it can terminate with
  `none`) and is allowed — the way to write a linked list / tree. **A non-opt
  `box<S>` field is an edge to S too** (a box always holds a value): `struct
  T { box<T> me; }` used to be accepted, and its zero value (`T t;` -
  `zero_box_init` <-> `build_zero_struct_init`) recursed until the parser's
  stack overflowed, even in a function never called.
- **`StructObject`** holds EITHER `bytes` (POD: a `def->size` C-laid-out buffer;
  `pod_get`/`pod_set` load/store a typed scalar or an inline nested struct at a
  field offset) OR `fields` (boxed). A POD field WRITE goes through
  `member_store` (a direct byte store, the twin of `subscript_store`); a
  POD field READ in `MemberExpr` returns a value
  (no per-field LValue). `==` is `memcmp` for POD, field-wise for boxed.
  **⛔ A STORE THROUGH BYTES NEEDS A PLACE, NOT AN LVALUE (2026-10-05).**
  A field of a FLAT struct array's element (`ps[i].x = v`) and a field of
  a POD struct embedded inline (`p.inner.x = v`) live in bytes no
  `LValue` covers, and a READ of either returns a COPY - so every store
  path that evaluated the base and wrote the copy raised NotLValueEx, in
  every engine, while README called the layout transparent. A store
  walks to a **`PodPlace`** (eval.h: the struct's first byte + its def)
  instead: `pod_place_elem` enters it at a flat element (bounds, the
  index's type, readonly and the slice/alias COW, exactly as the element
  store does), `pod_place_rooted_field` / `pod_place_step` descend inline
  POD fields, and `pod_place_store` / `pod_place_incdec` write. The
  tree-walker's `member_target` (member_store, the dyn inc-dec) and the
  VM/JIT's shared `vm_chain_walk` (StoreLValueChainV, IncDecChainV) both
  carry one, so the engines cannot drift. A place is entered only from
  an `LValue` (a variable, a global, a capture, or a chain from one), and
  the store runs OUTSIDE the walk's caret catch, so a compound op's error
  keeps the whole-expression caret (`op_caret`).
- **Flat `array<PodStruct>`** — `SharedArrayObj::Storage::structs`: a contiguous
  byte buffer + the element `StructTypeDef*` + cached `stride` (so the template
  never needs `StructTypeDef` complete). Created value-driven (a literal of
  same-type POD structs → `LiteralArray` mode 5) or type-driven for an empty
  `[]` whose destination is `array<PodStruct>` (`ArrHint::flat_s` +
  `Construct::arr_hint_struct`, honored by `LiteralArray`/`LiteralObj`), so
  `var a=[]; append(a, S(..))` stays unboxed. Hot paths touch bytes directly
  (subscript read/store, append, `==`, `to_string`, clone/const-clone,
  `static_type_from_value`); **`foreach` reuses one `StructObject`** across
  iterations
  (overwrite-in-place with a `use_count` COW guard, so a captured element keeps
  its value) - in the VM too since #110: `vm_struct_elem_into` copies the
  next element over the loop variable's own object when that slot is its
  only holder (`use_count() == 1`). Cold ops (insert/sort/map/...) **auto-promote** to a general array
  via `get_vec()`'s `promote_structs_to_general()` - IN PLACE, so every alias
  sees it (#53b, see the strs bullet) - so every existing array op
  works with no dedicated case and nothing throws. `array_storage` reports
  `"struct"`.

- **Direct (unboxed) field access** (M8, phase 8). The inferencer stamps a
  `TypeHint` on `s.x` when the field is a non-null int/float; `MemberExpr::
  eval_int`/`eval_float` then read it unboxed. `a[i].field` on a flat struct
  array reads the scalar STRAIGHT from the array bytes
  (`member_pod_array_scalar`) with **no per-element `StructObject`** built
  (guarded by `no_side_effects` so the base evals once) — `a[i].x` is within ~6%
  of `array<int>`'s `a[i]`. The resolved-local compound-assign fast path
  (`sx += rhs`) treats a `th==i` rhs (e.g. `p.x`) as an `eval_int()` read, so a
  reduction is fully unboxed.

- **Construct-in-place append** (phase 8). `append(flat_struct_arr, S(...))`
  recognizes a struct-constructor arg for the array's exact POD type and builds
  the element straight into the array's byte buffer
  (`try_construct_into_struct_array`, `eval.cpp`) — no temporary `StructObject`.
  Field args are coerced into a stack buffer first (a throw mid-construct leaves
  the array unchanged), then committed. Named/mixed args (already desugared) and
  nested POD work; a non-constructor / different-type arg falls back to the
  normal value-append (the arg is never evaluated twice). The byte store is the
  shared `pod_store_field` (also backs `StructObject::pod_set`).

- **Two value kinds, mirroring func's decl/object split** (`type.h` `TypeE`):
  `t_structtype` (trivial, `< t_str`, a raw `StructTypeDef *`) is the **type
  descriptor** the `struct` decl binds as a `const` in scope — callable
  (construction) and `.CONST`-accessible; `t_struct` (non-trivial, `>= t_str`,
  `intrusive_ptr<StructObject>`) is an **instance**. `TypeStruct` /
  `TypeStructType` in `src/types/struct.cpp.h`; wired through `ValueU`,
  `TypeToEnum`, `TypeNames`, `AllTypes`. **The inferencer types the
  descriptor used as a VALUE (`var dyn t = P; f(P)`) `dyn`**, as a builtin
  used as a value: its TypeSym (`struct_type` set) keeps the `dyn` its
  declaration gives it, because `commit_round` skips it like a
  function's (#95; the reset and the finalize loop leave a `dyn` alone).
  Committed, it took the round's empty accumulator and finalized as
  `none`: a `dyn` parameter refused it as "may be none", and a template
  or lambda given one was never instantiated, so the VM called a
  chunk-less base and aborted while `-tw` ran it.
- **`structtype.h`** defines `StructTypeDef` (owned by its `StructDeclStmt`
  under the tree-walker; under `-vm`, `vm_compile` MOVES ownership into the
  `VmProgram` so it outlives the AST teardown — the decl keeps a raw `def`
  alias. Program-lifetime either way:
  `name`, `fields` as `FieldDef{name, FieldKind, struct_ty, is_opt, slot,
  offset, annot}`, folded `consts`, plus the `Layout`/`size`/`align` fields the
  POD phases will fill) and `StructObject` (`RefCounted`: `def`, `readonly`, and
  a boxed `vector<LValue> fields`). `evalvalue.h` forward-declares both. It also
  defines **`TypeAnnot`** - the recursive parsed type behind the parameterized
  container syntax `array<T>`/`dict<K,V>` (see the "Parameterized containers"
  bullet above); `FieldDef::annot` and `Identifier::decl_annot` hold one.
- **Parser** (`pAcceptStructDecl`, `parser.cpp`): the `struct` keyword
  (`kw_struct`) → a `StructDeclStmt` (owns the `StructTypeDef`;
  `do_eval` binds the descriptor like a func name, so it works inside a function
  too). Fields are `[opt] TYPE name;` (a primitive keyword, `dyn`, or a
  struct-type name → `FieldKind`); `const NAME = expr;` members fold immediately
  (`make_const_clone`). v1 rejects `var` fields and `opt` on a non-ref field;
  and duplicate member names.
- **Construction is a call**: `Point(...)` parses as a `CallExpr`; what makes it
  construction is only that the callee is a struct descriptor (decided in the
  inferencer + at eval, never in the grammar). It reuses the named-arg pipeline:
  the inferencer's `lower_named_args` and `check_call` recognize a struct callee
  and build the `ParamSpec`/param-type list from the fields, so positional /
  named / mixed and the arity-range / per-field-assignability / non-opt-not-none
  checks all come from the shared machinery. `CallExpr::do_eval` →
  `construct_struct` builds the boxed instance; `coerce_struct_field`
  coerces a numeric field and **runtime-validates** each field's type (guarding
  a `dyn`-laundered value; the escape hatch is just declaring the field
  `dyn`). `type_of(Point(..))` is `StaticTypeKind::Struct`
  (`statictype.h`'s
  reserved `Struct` kind + `struct_def`/`struct_name`;
  `StaticTypeArena::struct_ty`).
- **Member access** (`MemberExpr::do_eval`): dispatch on the base — a `t_struct`
  instance → `def->slot_of(memUid)` field (an lvalue when mutable, an rvalue for
  a read-only/const instance so a write fails `NotLValueEx`) else a `const`
  member else not-found; a `t_structtype` descriptor → only `const_of`; a dict
  unchanged. `MemberExpr::memUid` (interned `UniqueId`, set in `pAcceptMember`
  beside the dict-key `memId`) drives the slot lookup. The inferencer types
  `s.field`/`Type.CONST` and validates membership; a `dyn`-base read resolves at
  runtime via the tag.
- **`const` works fully**: a struct construction folds **inside a `const` decl**
  (`construct_struct`'s own validation makes it safe), baked deep read-only by
  `make_const_clone`; `MakeConstructFromConstVal` / `clone_to_mutable` /
  `is_readonly_value` / `ShouldConstSymbolExistAtRuntime` /
  `static_type_from_value` all
  handle a struct value. Outside a `const` decl, construction is left a runtime
  `CallExpr` so the inferencer gives the precise field errors.
- **⛔ A STRUCT DECLARATION HAS ONE DEFINITION, WHICH ITS ORIGINAL NODE
  OWNS (2026-11-15).** `StructDeclStmt::clone` SHARES `def` (the clone's
  `def_owner` stays null): a struct declared in a function is one type,
  however many copies of that function exist - a template's instances, an
  inlined or specialized body, the typed copy a constant call runs
  (question 5). It used to copy the definition, so each copy made
  instances of ANOTHER struct: `t(1) == t("s")` was false for a template
  `t` returning its own `Q(1)`; a copy's `Q q = Q(x);` was refused
  ("'q' is declared 'Q' but is assigned 'Q'" - the annotation named the
  original's def); and a constant call's instance read a definition that
  died with the parse-time copy (heap-use-after-free). So the ORIGINAL
  declaration must outlive every value of its struct, and one place can
  break that: a declaration inside a function LITERAL written in a
  constant expression, which a bake frees (cse_materialize, a struct's
  const member) or a late fold retires (#96) while the value lives on -
  `const c = map(pure func(x) { struct Q { int a; } return Q(x); }, K);`.
  `collect_def_owner_funcs` (parser.cpp) finds such a literal (the
  outermost one around the owning declaration, when the value names its
  def - `collect_value_defs`) and the callers treat it as a literal the
  value NAMES (#47): a bake detaches it into `baked_funcs`, pDeferFold
  keeps no literal (the node stays and runs) and does not cache the
  value. A new place that frees a constant expression while keeping its
  value must ask it too. **⛔ The AST INLINER was a second such place, with
  no constant in sight (2026-11-16):** every inlining engine CLONES an
  argument into the body it pastes (a substitution, or the `$a = arg`
  temp) and the call it replaces dies with the original - so `app(func(v)
  { struct E { int n; } return E(v).n; }, x)` with an inlinable `app` left
  a pasted function building instances of a definition freed with the
  call: a heap-use-after-free in codegen, in every engine with the
  inliner on. A call with such an argument stays a call
  (`arg_owns_struct_def`, beside `binds_none` in the three engines). **A
  pass that CLONES a subtree and drops the original must ask whether the
  original owns a definition.** **And whatever lists a program's structs lists
  the OWNING declarations, over the complete walk** (`for_each_child_of`):
  `vm_compile`'s `take_structs` and `-vd`'s `collect_structs` (disasm.cpp)
  are the same walk on purpose - the image round trip compares the two
  lists, and a per-declaration list repeats a shared definition while a
  statement-only walk misses one declared in a function literal.
- **A TYPE ALIAS IS A CONST BOUND TO A DESCRIPTOR (maintainer chose it,
  2026-11-15; README *Type aliases*).** `const T = S;` - the type
  positions (`T t;`, `func f(T p)`, `array<T>`) resolve T through
  `lookup_struct_type`, which accepts any const bound to a
  `StructTypeDef *`, and `T.K` / a const-declaration construction fold at
  parse time. Three pieces make the rest work, and a new consumer of a
  struct NAME must work for an alias too: **the declaration is KEPT**
  (`ShouldConstSymbolExistAtRuntime` lists a descriptor, and
  `alias_literal` makes its initializer a `LiteralObj` of the descriptor,
  whatever expression named the struct), so a construction that runs at
  run time - `-nti`'s dyn call, the tree-walker - reads T (dropped like a
  scalar, it was "Undefined variable 'T'" in every engine); **the
  inferencer gives T's TypeSym the struct** (`bind_type_aliases`, off that
  literal - a multi-declaration's element, or a struct it spreads to
  every target), so every reader of
  `TypeSym::struct_type` - construction, named arguments, `T.CONST`, the
  literal-argument stamps - treats T as S; and **a catch clause names the
  struct through that symbol** (`resolve_catch_types`, question 25: the
  clause keeps the name as written - rewritten to the struct's own name
  by the parser, as it was until 2026-11-17, `catch (T)` was refused
  wherever that name is not the struct: inside `func f(S)`, or for an
  alias of a struct a function declared - and `hoist_globals` binds a
  top-level alias BEFORE any function body is walked, since functions
  come first in a block), refused like a type position when a binding
  hides the alias (`const_struct_binding`). Four more, each a bug until the
  review of that change: **a construction through a GLOBAL alias reads it
  first in the VM** (`CallExpr::ctor_alias`, stamped from
  `TypeSym::type_alias`; codegen's `emit_ctor_guard`, a LoadGlobalV before
  the arguments - in `compile_boxed_expr` for the planned and checked
  constructors, per element of a struct-array literal, before an
  append's in-place fields): the ctor ops build from the stamped def and
  never read the callee, so a construction that ran before `const T = S;`
  built an instance where the tree-walker raised UnboundSymbolEx (RULE
  2). A struct's own name binds at scope entry and a local or captured
  alias is read only after its declaration, so neither is guarded - **a
  new lowering that consumes a constructor call without going through
  `compile_boxed_expr` must emit the guard itself**. **A zero value's
  constructor call names the alias where the struct's own name does not
  name the struct** (`struct_name_here`, parser.cpp): `T t;` is `S(0)` by
  name, and inside `func f(S)`, or for an alias of a struct declared in a
  pure function, `S` is a parameter or nothing at all. **And the
  warning tier's struct names are every struct and alias declared at any
  depth** (`collect_struct_names`, resolver.cpp, by name): a construction
  through an alias, or of a struct declared in a function, was "a callee
  we cannot analyse" and drew the "might fail" warning. **A struct
  field written through an alias (`T s;`) is S's field**: the field
  parser stores the resolved struct's own name (`FieldDef::struct_ty`),
  and `field_static_type` asks `struct_def` first (`pod_ctor_arg_safe`
  asks nothing else) - by the written name the field was `dyn` and typed
  code using it was refused. Net:
  `tests/functional/120_type_alias.my`, the `type alias` `-rt` entries,
  a row of `unbound_call_warnings`.
- **⛔ A STRUCT IS A VALUE (maintainer, 2026-10-08;
  plans/struct-value-semantics.md).** Every copy is independent and SHALLOW
  (an array / dict field stays a shared reference); until then an
  assignment ALIASED a boxed struct while a flat array's element read was a
  copy. The copy is made at the WRITE, never at the move:
  **`struct_own(LValue *&holder)`** (eval.h) returns the object the holder
  may write in place, cloning it (shallow, mutable) into the holder first
  when its count is above one, the holder is BORROWED (#94: the caller's
  slot holds the count) or the object is read-only (a constant's). Every
  write INTO a struct goes through it, holder by holder down the chain:
  the tree-walker's `store_walk` (member_store, subscript_store's base,
  the dyn inc-dec, a mutating builtin's first argument -
  `store_base_value`, `sort` / `reverse` and an indirect call's
  `indirect_lv_arg0` included), the VM's `vm_member_store` /
  `vm_member_lvalue(_ref)` / `vm_chain_walk` (which an in-place builtin's
  CHAIN form and an indirect call's `A0::chain` walk too, #32), and the
  JIT's inline field store, which declines on
  `memberv_shared` / `memberv_borrowed` / `memberv_readonly`. Three rules
  a new write path must obey: **own the holder BEFORE deriving any pointer
  into the object** (a pointer taken earlier points into the object the
  holder no longer holds); **use the holder struct_own hands back**, never
  the one passed in (an array element is detached first,
  `LValue::write_target`, and may then live in new storage); and **a pass
  must never make two names one slot** where one is written through a
  member - the AST inliner temp-binds such a parameter
  (`param_member_written`), and `collapse_locals` counts a write THROUGH a
  local as a write of it. The bytecode inliner is safe only because its op
  whitelist admits no store-through op. A field of a VALUE is not a
  location (`member_store_step` passes `rooted` only for a slot). A
  `const` PARAMETER's struct is read-only at compile time when its type is
  known (`check_const_param_store`): its walk follows struct-VALUE member
  steps only, and stops at a step into a reference (a box's value, a field
  of a box<P> or a class instance) - refused only when that reference IS
  the parameter; no engine enforces const on a
  parameter at run time. `StructObject::readonly` still backs a deep
  `const`. `==`
  is structural between same-`def` instances (`TypeStruct::eq`); `hash`
  combines the field hashes (see *Universal `hash()`* above), so a struct can be
  a dict key. **Deferred** (plans/language-deferred.md): `var` fields
  (call-site field inference), `opt` scalar fields, methods, and struct
  SUBTYPING (`assignable` accepts equal struct types only).
- **A FIELD-LESS struct is SUPPORTED, not deferred** (settled 2026-08-13 —
  the docs had said "rejected at decl time" while the parser accepted it,
  untested, since the feature shipped). `struct Unit {}` — and a struct
  declaring only `const` members, since consts are type-level — parses to a
  zero-field descriptor, and `compute_layout` returns EARLY with
  `layout = boxed, size = 0`. That early return is the load-bearing part:
  a field-less struct is never POD, so an `array` of it is a general array
  and **the flat-struct path's stride is never 0**. WATCHED FAILING —
  making a zero-field struct `Layout::pod` (which the archived plan
  proposed as "size 0, trivially POD") does not merely change
  `array_storage`, it is **undefined behaviour**: UBSan reports "null
  pointer passed as argument 1, which is declared to never be null" at
  eval.cpp's flat-struct copy. Construction,
  equality (always true within a type), `hash`, dict-key use, `clone`/
  `deepclone`, `Unit u;` zero-init, `throw`/`catch` and `.myv` round-trip
  all work and are pinned by the `struct:` empty-struct tests. The useful
  case is a payload-less exception marker type.

- **⛔ A CLASS IS A STRUCT WITH REFERENCE SEMANTICS
  (`StructTypeDef::is_class`, plans/class-and-box.md, step 1 2026-10-08).**
  `class Name { ... }` parses as a struct declaration (`kw_class`,
  `pAcceptStructDecl`) and its instances are the same `StructObject` with
  the same `t_struct` tag - EVERY difference is decided by
  `def->is_class`, never by a second type tag. Six rules, each the place a
  new struct-handling site must ask:
  - **`struct_own` hands back the object itself** (never a copy, never
    `write_target`), and throws `CannotChangeConstEx` for a read-only one.
    Every write path already funnels through it. The JIT's inline
    field-store tier leaves out its two VALUE guards (`memberv_shared`,
    `memberv_borrowed`) for a class def at compile time, and for a
    `boxed` instance at run time (a `box<P>`'s def is the struct's).
  - **A class is never POD** (`compute_layout` returns boxed): POD is what
    may be embedded BY VALUE - inline in a struct, flat in an array - so
    every `is_pod()` consumer treats a class as a pointer with no change.
  - **`==` and `hash` are identity.** `hash` uses `StructObject::ident`, a
    number from `g_class_ident` (structtype.h) - NOT the address, which
    would make a class-keyed dict's iteration order differ between runs,
    engines and a `.myv` load. The counter restarts at 0 in the
    ParseContext ctor (a program's constants) and at
    `CLASS_IDENT_RUN_BASE` where a run starts (`vm_run`, the root
    `Block::do_eval`), so every engine numbers its instances alike; a
    copy (`clone`) is a new number. A collision costs a probe: `==` is the
    pointer compare.
  - **Identity must not be duplicated or merged by a compile-time pass.**
    So a class instance is made at compile time ONLY by a `const`
    declaration's initializer (`CallExpr::in_const_decl`, also set for a
    struct's const member); a pure function cannot construct one (the
    parser refuses a class it can name, the construct dispatch one named
    later); `Identifier::names_class` makes a function impure
    (`func_body_is_pure`), so no fold, CSE or unroll merges two
    constructions; and `cse_key_rec` refuses a class construction, so two
    `const` declarations are two objects. `make_const_clone` keeps a class
    instance's identity: a dict KEY's is left alone (`key` true - its hash
    does not change with its fields), a constant's is frozen IN PLACE.
  - **The loop transforms treat a class field as shared storage**
    (`fr_member_of_value` is false for a class base; `th_val` is false for
    a class) - `y.n = 1` may change `x.n` when they are one instance.
  - **`.myv` v33**: a StructDef's `is_class`, and the `cls` value record -
    an instance written once with its number, later occurrences as a
    reference to it, so identity and hash survive a load. The loader now
    also checks every stored struct value against its def (class or not,
    POD or not, its size or field count).
  An `array<C>` holds references, flat (*Flat CLASS storage* above), and
  a struct or class may name ITSELF in a field's annotation
  (`array<Tree> kids`, `ParseContext::decl_self`, consulted by
  `lookup_struct_type` - a type annotation otherwise needs a declared
  struct). `opt` is allowed on a class-typed field (a null reference) and
  still not on a struct-typed one; a forward reference is checked by the
  inferencer's `check_opt_struct_fields` (`FieldDef::loc`, compile-only).
  The same function refuses a field type no struct or class of the
  program takes ("'Nope' is not a type", at `FieldDef::type_loc`) - only
  when `Inferencer::closed_world` (set by `infer_types`): a REPL input
  may be followed by the one declaring it, and a parse-time call's copy
  holds only the structs the call reaches (until 2026-11-13 such a field
  compiled and its constructor refused every value at run time).
  Net: `tests/functional/81_class_reference_semantics.my`, the `class:`
  `-rt` entries, the class `alias:` layer case, the `driver_checks` image
  case.

- **⛔ A BOX IS A REFERENCE TO ONE VALUE - TWO REPRESENTATIONS, ONE SET
  OF HELPERS (plans/class-and-box.md, step 3, 2026-10-08; README
  *Boxes*).** `box(v)` (a run-time builtin, never folded) and the prefix
  `*` (`DerefExpr`, `ConstructType::deref`, a LOCATION). A `box<P>` of a
  struct is a `StructObject` with `boxed` set - every class rule above is
  asked of the OBJECT through `StructObject::is_ref()` (class def or
  boxed), so a new site that asks `def->is_class` about an instance is
  wrong for boxes; a box of a scalar or a string is the `t_box` value kind
  (`BoxObj`, structtype.h; `src/types/box.cpp.h`). Rules a new site must
  keep:
  - **Every engine goes through `box_make` / `box_load_want` /
    `box_store` (eval.h).** `*b` checks the box against the one the
    inferencer proved (`DerefExpr::want`, the VM's LoadBoxV `b`): a box a
    `dyn` laundered into a `box<int>` place raises at the `*`, so a typed
    consumer of the result never reads a misfit. `box_store` checks the
    box's own element kind. The JIT (class step 4) reads or writes an
    int / float box IN PLACE behind the box tag and the BoxObj's kind
    byte - the kind compare IS the want check, so an arm that skips it
    reads a misfit's raw payload - and calls the same helpers for every
    other shape.
  - **A `box<P>` of a POD struct is a reference that is POD** - the one
    such object (a class is never POD). A store path that meets a
    reference instance as a VALUE (an element of a flat reference array,
    a field) holds it (a local `LValue`, then struct_own hands back the
    object itself) or enters its bytes as a place (`pod_place_ref`);
    `vm_member_lvalue_ref` returns null for its POD field rather than
    index the empty `fields`. Watched: without it `bps[1].x = 50` was
    NotLValueEx in the tree-walker and a vector-index abort in the VM.
  - **A copy that is a VALUE consumes no identity number**
    (`StructObject(o, value_copy_t)`): `*bp` reads one, `box()` copies a
    struct in with one - so how many copies an engine makes cannot move
    the identity numbers a hash depends on.
  - **A rebuild in place must ask `boxed`.** The constructors' H1 reuse
    (`vm_struct_ctor`, the planned ctor, the C4e establish, the JIT's
    inline guard) overwrites the object its destination slot holds when
    the def matches - and a box<P> has P's def. Without the test a `dyn`
    variable or a temp that last held `box(P(..))` turned the next
    `P(..)` into a box (`tests/functional/94_struct_reuse_boxed.my`).
  - **Flat struct storage holds VALUES, so it asks `is_ref()` beside the
    def.** A box<P> has P's def and P's bytes: an array literal that
    began with a P value (`build_array_from_values`), a store and an
    append through a `dyn` name (`flat_store_core`, `arr_push_value` /
    `arr_elem_fits`) packed it into the bytes, and a write through the
    element no longer reached the box (2026-11-14,
    `tests/functional/117_box_in_struct_array.my`).
  - **A store through `*` writes shared storage**: `lvalue_chain_root`,
    `fmi_base_id`, `fr_base_id` and `fr_store_reaches_shared` walk through
    a `DerefExpr`, and `fr_immutable` never treats `*b` as invariant.
  - **The zero value of `box<T> n;` calls the BUILTIN** -
    `Identifier::builtin_only`, which the inferencer and the resolver bind
    to the builtin table whatever a scope declares (a program may have its
    own `box`).
  Net: `tests/functional/84_boxes.my`, the `box:` / `box ti:` `-rt`
  entries, the `box:` layer cases, the `repl: box` case.

## Error model
## Error model

`errors.h` defines an `Exception` base (`name`, `msg`, `loc_start`, `loc_end`)
and two macros:

- `DECL_SIMPLE_EX` — parse-time / internal errors (`SyntaxErrorEx`,
  `InternalErrorEx`,
  `CannotRebindConstEx`, `ExpressionIsNotConstEx`, …). **Not catchable** from
  script.
- **Compile-time type errors** (`TypeMismatchEx`, `NullabilityEx`,
  `WrongArgCountEx`, `DynRequiredEx`, `OptRequiredEx`) — from the inferencer
  (see
  "Static type inference"). Plain `Exception`s (not `RuntimeException`s), so
  **not catchable** from script; each carries a custom interned message + `Loc`.
  A statically provable type error is reported here, before the program runs.
- **The ASSIGNABLE-SHAPE rule (maintainer's call, 2026-08-06).** When
  not-an-lvalue is decidable from the target's SHAPE, it is a COMPILE failure
  (`SyntaxErrorEx`, from `pExpr14` in the PARSER - so it needs no type
  information and no pass a flag can disable); when it depends on a runtime
  VALUE it stays the catchable `NotLValueEx`. Exactly five forms can denote a
  location: `Identifier`, `IdList`, `Subscript`, `MemberExpr`, `DerefExpr`
  (`*b`, a box's value). A literal, a
  call result, an arith/compare/logical chain, a ternary and a SLICE are
  values, so `s[0:1] = v` / `(a+b) = 3` / `f() = 3` are refused at compile
  time. So is an OPTIONAL member `a?.f` (a value - none when `a` is none),
  as the target of `=`, a compound assignment AND `++` / `--`
  (`pRefuseOptionalTarget`, 2026-10-05). **ONE helper, `pRefuseUnassignable`,
  applies the rule to all three** - the `++`/`--` operand skipped the
  four-form half until 2026-10-05, so typed code got the inferencer's
  TypeMismatchEx and -nti's `f()++` / `(a+1)++` / `s[0:1]++` failed at
  run time in the tree-walker and at compile time in the VM. Typed code got a NullabilityEx for
  `++`/`+=` but a plain store for `=` in the tree-walker, which the VM
  refused to compile (NotLoweredEx), and with -nti the tree-walker raised
  NotLValueEx even for a non-none base. A CONST element target lands
  there too, because the parser already
  folded `K[0]` to its literal - which is right: it IS decidable. **So does
  every other element or field of a constant (2026-10-07):** a MemberExpr
  target with `is_const` (`K.k = v`, `P.CONST = v` - a member is not
  folded, so it reached run time as NotLValueEx), and a subscript whose
  FOLD fails with KeyNotFoundEx / OutOfBoundsEx (`K["missing"] = v` used to
  fail with the READ's error). The parser cannot tell a store from a read
  when it folds the subscript, so that error is DEFERRED
  (`ParseContext::pending_fold`, the node marked `nc_folds`): a target is
  refused by `pRefuseUnassignable`, and otherwise `pExpr14` rethrows it when
  its expression ends - each `pExpr14` owns the entries added inside it, so
  an index parsed inside `K["z"][i]` cannot rethrow its base's error. The
  one expression not parsed through `pExpr14`, a foreach container, checks
  the same way. The same
  const reached through a PARAMETER is not folded, keeps its Subscript shape,
  and still raises the runtime `NotLValueEx`. This closed two divergences: the
  tree-walker reported a slice target as `TypeErrorEx` "does NOT support slice
  operator []" (misleading - the type slices fine, the RESULT is not a
  location), and the no-fail codegen could lower neither a slice nor an
  arithmetic target, so the VM raised a NON-catchable `InternalErrorEx` where
  the tree-walker raised a catchable `NotLValueEx`.
- **A STORE THROUGH A VALUE HOLDS ITS ROOT (maintainer's call,
  2026-10-06).** An element or field of ANY expression is a location, and
  `f()[0] = v` is `{ var t = f(); t[0] = v; }` (README, *Storing through a
  value*). The tree-walker raised NotLValueEx for an array or struct (and
  stored into a dict), the VM refused to compile it, and an inlined `f`
  made it a store through a variable. Both engines now HOLD the root:
  eval.cpp's `hold_store_base` wraps a non-`LValue` root in a caller-owned
  `LValue` (and `MemberExpr::access` takes `rooted`, true for every store,
  so a boxed field of a held struct is an lvalue for the store's length);
  the codegen's `hold_store_base` compiles it into a FRESH temp, after the
  rvalue and before the keys, named as a local base of `StoreLValueChainV`
  / `IncDecChainV` (the rvalue-root kind 3 is gone, myv v30). **It had to
  be every base expression, not only a call** - a ternary, a literal, an
  element of a value. **And the AST inliner leaves a call at a store root
  a CALL** (`store_root_call`, resolver.cpp: an assignment or inc-dec
  target's root, an in-place builtin's first argument): inlined, the
  body's expression - a name, an element - takes the call's place and the
  store lands in THAT location, which is not the held copy for a flat
  struct element (a read is a copy; a slice view's copy is the same slice
  since question 3, so that case is now only conservative). **The
  in-place builtins follow the rule** (`append(f(), x)`):
  the tree-walker holds a value first argument (`lv_builtin_target`,
  types.cpp), the VM compiles it into a fresh temp (the path the sort
  family had), and the element / member forms hold a non-location element
  or field (`vm_builtin_elem_target`, `vm_member_lvalue`'s `hold`) - they
  raised NotLValueEx. That temp target exposed a use/def row reading
  AppendV's DUAL `a` as one literal: a call site at pool index > 0 hid the
  read, and E1 dropped the call's write. **Every STATEMENT store compiler declines a held
  root** (`as_container_base`), so such a statement reaches gen_stmt's
  discarded-expression fallback and the two value forms above - keep it
  so: the inc-dec value form's read + mutate (`incdec_lvalue_pure`)
  evaluates the lvalue TWICE, and a held root is a fresh object at each
  evaluation. A routing of the statement form straight to the chain op
  made an inlined `++fresh()[1]` read 8 from a second `[9, 8]`. Pinned by
  `tests/functional/75_store_through_value.my`.
- **`UncatchableRuntimeException` (2026-08-08) — a RUNTIME exception a
  script may NEVER handle.** `RuntimeException` used to conflate two
  unrelated things: *"travels the VM/JIT conveyance, so it gets frames and a
  caret"* (an IMPLEMENTATION property) and *"a `catch` clause may name it"*
  (a LANGUAGE property). They are split now, because the two channels out of
  a JIT fragment are NOT equal: `g_vm_jit_exc` is typed on `RuntimeException`
  and re-raises through `vm_raise` (frames + the baked caret), while a plain
  `Exception` is not carried at all and propagates as a raw C++ throw through
  JIT-generated code — which has **no unwind information**, so the unwinder
  finds no handler and calls `std::terminate`. That was a real SIGABRT
  (`var c = func[zz]() => zz;`, exit 134).
  Members: **`InternalErrorEx`** (an interpreter-BUG tripwire — `get_vec()`
  on a flat array, `pod_get` field validity, a `default:` over a closed enum,
  the codegen-proved arms in vm.cpp; it must RENDER, never abort),
  **`UndefinedVariableEx`** (REPL-only since FIX-1 #130 makes it a compile
  error in a script) and the two REBIND errors, **`CannotRebindConstEx`** /
  **`CannotRebindBuiltinEx`** (REPL-only at run time too: a script's rebind
  is the resolver's compile error below; as plain `Exception`s they once
  printed no backtrace and ran no `finally`). Declared with
  `DECL_UNCATCHABLE_EX`. **An error a RUN can raise must be one of these
  two kinds - a catchable or an uncatchable `RuntimeException` - never a
  plain `Exception`, which only compile time may throw.**
  **Enforcement is BOTH ways**: naming one in a catch clause is a COMPILE
  error (`is_uncatchable_ex_name`, checked in the parser's catch-clause
  parse), and `is_catchable()` is tested by BOTH matchers
  (`vm_catch_match`, `do_catch`) **before any name comparison**, so the
  parenless catch-all cannot swallow one either. Both halves are
  sabotage-pinned.
- **A STORE INTO A BUILTIN OR A CONST NAME IS A COMPILE ERROR, decided by
  the BINDING (2026-10-06, the resolver's `check_rebind`).** An assignment,
  compound assignment or inc-dec target (each `IdList` member too) that
  resolves to a builtin, or to a const binding - a `const` declaration
  (`FuncState::const_slots`, `const_global_slots`), a struct name, an
  explicit `pure func` name - is refused with the target's caret, even in
  code that never runs. A local is answered at the write; a global or a
  builtin once the escaped uses are stamped (`check_rebinds`). **NOT the
  parser's `Identifier::is_const`:** that mark says the name was found in
  the const scope, which a parameter, a capture, a foreach or a catch
  variable of the same name does not change - codegen deciding stores on
  it made the VM refuse a rebind of such a binding while the tree-walker
  stored it. Codegen no longer emits a rebind throw (ThrowKind lost both,
  myv v31). The REPL keeps its top-level names in the map, so there the
  store raises when it runs.
- **`OutOfMemoryEx` (2026-10-05, catchable - the maintainer's choice) IS
  ALSO A `std::bad_alloc`,** and `main` installs a `new_handler`
  (`ml_out_of_memory`) that throws it. `operator new` may only throw a
  bad_alloc, and as a RuntimeException every catch already in place - the
  VM dispatch, each JIT status helper, a script's `catch` - conveys it, so
  no site needed a new arm. Two halves: a builtin that builds a result to
  a SIZE the program gives reserves it whole first (`reserve_or_oom`,
  evaltypes.cpp.h - a count past `max_size()` or a refused reservation is
  OutOfMemoryEx at the size argument; `make_array` reserves before its
  first callback), and growth (`s += s`) raises where the allocation is
  refused. UNDER ASAN its own throwing `operator new` aborts on a refusal
  whatever the options say (the sanitizer cannot call the new_handler), so
  `reserve_or_oom` first asks the NOTHROW form (`ML_RESERVE_PROBE`, ASan
  builds only), which `allocator_may_return_null=1` - set by
  `__asan_default_options`, mylang.cpp, the one copy of that hook - makes
  return null; past ASan's 1 TiB maximum it is not asked at all, since ASan
  prints a pid-stamped warning before refusing such a request and two
  engines' stderr could never agree. Growth under ASan still aborts. NOT
  coverable: a refusal inside a `noexcept` path
  (terminate) and the OS killing an over-committed process. Nets:
  `tests/functional/66_out_of_memory.my` (sizes past every machine, so
  nothing is touched), the `out of memory:` `-rt` cases, and
  `driver_checks`' growth case under `ulimit -v` (non-ASan builds).
- `DECL_RUNTIME_EX` — subclasses of `RuntimeException` (adds `clone()` +
  `[[noreturn]] rethrow()`):
  `DivisionByZeroEx`, `TypeErrorEx`, `OutOfBoundsEx`, `KeyNotFoundEx`,
  `NotLValueEx`, `NotCallableEx`,
  `AssertionFailureEx`, `CannotOpenFileEx`, `InvalidValueEx`. These are the ones
  script `try/catch`
  can handle (matched by name; a clause may name one only if it is in
  `is_catchable_ex_name`'s list).
- **User exceptions are STRUCTS.** `throw <struct instance>`
  (`ThrowStmt::do_eval`, `eval.cpp`) wraps the instance in an
  `ExceptionObjectTempl` (`exceptionobj.h`) — a `RuntimeException` whose C++
  type name is `"DynamicExceptionEx"`, whose `dyn_name` is the **struct type's
  name**, and whose `data` EvalValue is the
  struct itself. `throw` accepts only a struct instance, or a caught built-in
  exception object (re-throw); anything else is a `TypeErrorEx` (and a
  statically-known non-struct/non-exception throw is a compile-time
  `TypeMismatchEx` from the inferencer).
  **⛔ A CLAUSE CATCHES A STRUCT BY IDENTITY (question 25, 2026-11-16)**:
  the inferencer's structural pass (`resolve_catch_types`, so -nti too)
  resolves each clause name where the clause is written and stores the
  `StructTypeDef *` in `AllowedExList::defs`; codegen copies it into
  `Chunk::catch_keys` (the `.myv` stores it, v42), and BOTH matchers
  (`do_catch`, `vm_catch_match`) compare it with the thrown instance's def
  (`exc_struct_def`: null for a built-in exception or a box). A null def is
  a built-in exception's name (`is_catchable_ex_name`, errors.h - which
  then matches NO struct, even one named like it) or, in an OPEN world
  only (the REPL, a parse-time copy: `closed_world` false), a name nothing
  declares yet, which matches by name; in a script such a name is a
  compile error. So a function's private struct is caught outside it only
  by a catch-all, and `catch (dyn as e)` is the catch-all that binds (no
  exList, an asId). Three rules the first version got wrong (2026-11-17):
  **a built-in name catches no struct OBJECT, a `box<P>` included**
  (`exc_struct_def`'s `is_struct`; a box, which a `dyn` can throw, has a
  null def and compared its struct's name); **a clause resolves through
  the name AS WRITTEN** (an alias's symbol - see *A TYPE ALIAS* above);
  and **a call the COMPILER runs catches by identity too**: a function run
  at parse time may not have been through the inferencer (an untyped run,
  `-nti`, a name a typed copy does not declare), so `do_catch` resolves a
  clause with no def in the const scope chain where it runs
  (`const_scope_struct` - that chain is the lexical one), and a name bound
  to no struct there catches nothing: its struct is declared further
  down, so no instance exists yet. It compared names, so `const K = f(1)`
  caught another function's private struct where `f(runtime(1))` did not.
  `pt_collect` declares a clause's struct in a typed copy, whose own
  inference then resolves it. `catch (T as e)` binds `e` to the
  **struct instance** (`exObj->get_data()`, so `e.field` works) when the
  exception carries one, else to a fresh `ExceptionObject` wrapper (the
  payload-less built-in case — printable/re-throwable). The catch variable
  has the struct's type when its clause names ONE struct (an annotated
  symbol, `ann_struct`), and is `dyn` otherwise. `finally`
  runs via a scope guard; `rethrow` re-throws a COPY of the saved exception
  with the rethrow site's `Loc` (the saved one stays as caught, for a second
  `rethrow` and for the chain below). (The old `exception()`/`ex()`/`exdata()`
  builtins were removed once structs existed — a struct field IS the
  payload.)
- **IMPLICIT EXCEPTION CHAINING (question 12, Python's `__context__`).** An
  exception LEAVING a catch body, or a `finally` that runs while one
  propagates, remembers the exception that body handled:
  `RuntimeException::context`, set by the ONE shared rule
  `exc_note_context` (eval.cpp) - a clone of the handled exception, its
  backtrace dropped, attached at the chain's TAIL (escapes run innermost
  first, so each outer handled exception is older than everything already
  in the chain); not when the leaving exception IS the handled one
  (`serial`, copied by clone, or the same struct payload); at most
  `EXC_CONTEXT_MAX` deep (`context_cut` records the refusal), so a
  recursion through catch bodies costs no walk per escape beyond that.
  `format_exception` prints the chain oldest first. The tree-walker calls
  the rule from `run_handling_body` around each catch body and each
  pending-exception finally. The VM calls it from `vm_dispatch_exc_body`
  as it POPS a **chain marker** (`HandlerSite::chain`): codegen runs every
  catch body under a guard region chaining to its try (with a finally the
  guard was already there, #91), and splits the finally: the NORMAL exits
  run one copy under no marker - the path that throws nothing pays nothing
  (it measured +21% Ir on 72_exc_finally when the one shared copy pushed a
  marker) - and each fin_pc names a RERAISE copy, entered only by the
  dispatch, under a marker chaining to the region that parked the
  propagating exception. For that the
  dispatch now PARKS EVERY caught exception (`has_rethrow` is gone, myv
  v38), and `Rethrow` / `jit_rethrow` raise a CLONE and leave it parked -
  moving it out made a second `rethrow`, after an inner `try` caught the
  first, abort the VM. **It is freed when the tree-walker frees its copy**
  (the object census, `tests/int/12_census.my`, compares the engines):
  a catch body's normal exit and every flow op leaving one emit
  `SetPend` with `target2 = 1` (the JIT calls `jit_drop_caught`), and the
  dispatch frees a marker's exception once it has chained it - the body
  that handled it is over, or a new exception superseded it. A flow op's INLINED finally copy gets no marker: it
  runs with nothing propagating. The value a `catch (T as e)` binds for a
  payload-less exception is a FRESH `ExceptionObject` (name, data, serial):
  no chain (a class payload holding it could close a reference cycle), and
  no caret or frames - a COPY used to carry both, so a `throw` of it later
  carets the old raise and spliced its frames under the new ones. `throw
  e` inside the catch is still the handled exception, by serial, and
  takes its chain from there.
- Always pass `Loc start, end` to thrown exceptions where you can, so
  `mylang.cpp` can render the caret.

### Error location & caret rendering

- **A `Loc`'s `end` is "last-char-column + 2"**, so the caret width is
  `loc_end.col - loc_start.col - 1` (and the printed end column is
  `loc_end.col - 1`). A construct that ends with a closing token sets
  `end = <that token's loc> + 2` (e.g. `CallExpr`/`Subscript`/`Slice` through
  their `)`/`]`, array/dict literals through `]`/`}`). Keep this convention when
  adding constructs, or carets will be off by one or two. **An expression
  ends at its LAST PART's end** (a chain's last operand, a member's name, a
  unary or inc-dec operand, an assignment's rvalue) - **never at the next
  token's start** (`c.get_loc()` after consuming): that is right only when
  exactly one space follows, so `d.zz     + 1` underlined the spaces and
  `d.zz+1` one column too few (fixed 2026-10-05; statements still use it).
- **`Construct::eval`** stamps a node's `start`/`end` onto any escaping
  exception that has no loc yet — so an error gets the loc of the *innermost*
  node whose `eval` it traversed. Because `RValue()` and the type ops throw with
  *no* loc, that used to be the whole enclosing expression. The operator ladder
  (`eval.cpp`) now routes operand evaluation through `num_binop_loc` /
  `logop_loc` / `stamp_operand_loc`, and `Expr14`/`CallExpr` wrap their
  rhs/callee evals, so undefined-variable / type / division errors point at the
  **offending operand** (e.g. `var y = foobar` marks `foobar`, not `y =`).
- **Multi-line spans**: `dumpLocInError` (`mylang.cpp`) renders every source
  line in `[loc_start.line, loc_end.line]` with a caret row per line (start from
  `loc_start.col` to EOL, full middle lines, end line up to `loc_end`).
- **`defined()`-GUARDED NARROWING (#135, 2026-08-09).** FIX-1 refuses a name
  declared nowhere, which left no way to feature-test one. Dart's
  promote-after-a-test is the model: the name that was CHECKED is tolerated
  and nothing else — deliberately NOT "code the DCE will delete may say
  anything", which would lose the typo protection wholesale. The guarded code
  still VANISHES (`defined(x)` folds false, the DCE drops the branch); the
  narrowing only lets it COMPILE. `collect_defined_guards` + a scoped
  `guarded` stack in the resolver's `walk`, consulted at BOTH FIX-1 sites —
  the in-walk one and the `escaped_refs` one, which needs the answer recorded
  on the EscapedRef at PUSH time because it runs after the walk.
  **⛔ TESTING IT NEEDS A COMPILE-ONLY ORACLE.** A tolerated name in a script
  stays unresolved and throws `UndefinedVariableEx` at RUN time — the SAME
  type the compile refusal throws — so a `tests` entry cannot tell "refused"
  from "failed later", and a polarity case written there passes either way
  (watched: with the else-arm polarity broken, that version stayed green).
  The polarity cases run parse+infer+resolve only.
- **COMPILE WARNINGS — the THIRD tier (step 7, 2026-08-09).** The rule is
  PROVE -> fail, SUSPECT -> warn, `--strict` -> enforce. `prove_unbound_calls`
  refuses what it can prove; `warn_unbound_calls` reports the residue it
  DECLINED — a conditional call, a conditional read, a call in a loop body —
  in GCC's spirit ("this variable might be uninitialized"). The two cannot
  double-report **by construction**: the prover THROWS on everything it
  proves, so anything reaching the warning pass is exactly what it could not.
  Warnings are **COLLECTED** into `g_warnings` (inferencer.h), not printed at
  the raise site: the compiler has no diagnostic stream, and a pass writing to
  stderr directly would be untestable and would interleave with the script's
  own output. The driver drains the list and renders each with the same caret
  machinery an error uses; `-rt` reads the vector instead. **A warning that
  cannot be located is barely a warning** — the test asserts every one carries
  a loc and a message. It is TRANSITIVE and resolves write-once aliases
  exactly like the error tier — the two share `build_reachable_reads` and
  `callee_of` and differ only in which paths count. The one-hop case in that
  table expected ZERO until the call-graph fixpoint landed, and the pin
  worked as intended: it FAILED the moment the behaviour improved, instead of
  letting the improvement go unnoticed. Keep writing them that way.
  **IT HAS TWO STRENGTHS, and the WORDING is the contract (#146,
  maintainer-set 2026-08-09).** `"this call MAY fail: g is not bound until
  later"` means the callee is KNOWN and provably reaches `g` on some path —
  only whether that path runs is open. `"this call MIGHT fail: the callee is
  not known here, and g is not bound until later"` covers the shapes no
  cheap analysis can bound — a container element, a parameter, a REASSIGNED
  name — and **is allowed to be a false positive**, which is exactly what
  "might" announces. Two things keep the weak arm from being noise, and both
  are sabotage-pinned: it fires only for a global that SOME function
  actually reads (an opaque callee cannot fail on a global nobody touches),
  and `call_is_opaque` excludes BUILTINS and STRUCT CONSTRUCTIONS — `print`
  is C++ and `P(1)` binds fields, so counting either as "a callee we cannot
  analyse" warns on nearly every program (removing that exclusion makes
  `runtime(0)` itself warn, watched). Measured over samples/ + bench/ +
  tests/functional/: **ZERO** warnings, while 76_funcval_dispatch — which
  has exactly this call shape — warns the moment one of its globals moves
  below the call. **A test of this tier must assert the STRENGTH, not just
  the count**: the two arms are both one warning, so a bare count lets a
  "might" satisfy a case that means the definite statement (the `needle`
  field in the `unbound_call_warnings` table).
- **⛔ NO INPUT MAY CRASH THE INTERPRETER (#137, 2026-08-09).** Every `.my`
  file ends in a DEFINED outcome — a compile refusal, a thrown exception, or a
  clean run. Two real crashes were found by simply trying degenerate inputs:
  an **EMPTY program** (also a comment-only file, or one the DCE empties like
  `if (false) { print(1); }`) had no `Frame`, and `EnterNative` formed
  `ctx.frame->slots` on the null pointer — UB, and SILENT in a release build
  because nothing reads it; and **~800 levels of nesting** blew the C stack of
  the recursive-descent parser (a SIGSEGV in release, an ASan DEADLYSIGNAL in
  debug). Fixed by refusing to JIT a frameless chunk (plus an `ML_VM_CHECK`
  stating the invariant at the one line that would form the bad address) and
  by `ParseContext::MAX_NEST`, a scoped depth cap in `pExpr01`, `pStmt` **and
  `pBlock`** — a bare `{ ... }` reaches `pBlock` from its own loop and never
  through `pStmt`, so the statement guard alone left `{{{...}}}` unbounded —
  **and `pTypeAnnot`** (a type annotation recurses on its own,
  `array<array<...>>`; unguarded until 2026-10-12, a 20000-deep one
  overflowed the stack). A new recursive parse function takes a
  `NestGuard`. **And what a function on the recursion path keeps on
  the stack is paid once per level, up to MAX_NEST:** under ASan every
  local has its own slot, so `pExpr14_body` at ~6 KB made 256 levels of
  `[[[...]]]` overflow macOS's 8 MB stack (2026-10-21). Work done after
  the recursive call lives in a noinline helper (`pExpr14_tail`).
  **⛔ A LEVEL IS A LEVEL OF THE TREE, NOT ONLY OF THE PARSER'S RECURSION
  (#98, 2026-10-24):** every later pass walks the tree recursively, so any
  syntax that nests nodes counts - a unary operator, the ternary's else
  arm, `??`, an assignment's value, a lambda's `=> body` (each a
  `NestGuard` around its recursive call) and a postfix chain (`f()()`,
  `a[0][0]`, `a.b.c`: `NestSteps`, one level per step, given back when
  the chain ends). None of them was counted, and 20000 of any overflowed
  the stack in the parser or the inferencer. An arrow body takes TWO
  levels, the Block and ReturnStmt it desugars to, as `{ return e; }`
  does: at one, 250 nested lambdas ran three `Inferencer::check` frames
  (7.3 KB each under clang ASan) per level and overflowed 8 MB, where
  every other shape fits in 6. `nesting_limit_runs` runs
  each shape at the deepest depth the parser takes through every engine;
  a pass that is superlinear in depth shows there as time (the callee-set
  analysis asked `type_of` of a chain's whole subtree at every level -
  `cs_can_hold_func` is memoized per no-type-change window now,
  `CsHoldMemoScope`). Since codegen's recursive frames are ~20 KB per
  level under clang ASan and arm64 ASan frames ~1.6x that, macOS links
  with a 16 MB main-thread stack (both build systems). So does a WASI
  build (a-Shell; the Makefile, by `$(CXX) -dumpmachine`, since `uname`
  says Darwin there too): `-z stack-size`, plus `--stack-first` so that
  an overflow traps instead of overwriting the data below the stack.
  **The oracle is the debug+ASan+UBSan lane; a release build hides all of
  this.** When you add a runtime path, ask what it does with a program that has
  no statements, no slots, or absurd depth.
- **⛔ ONE OP CAN NEED TWO CARETS, AND `locs` HOLDS ONE (#127, 2026-08-08).**
  A container store `g[0] = v` has two error spans: an OOB / key / type error
  carets the WHOLE lvalue (`g[0]`), an UNBOUND-GLOBAL base carets only `g` —
  because in the tree-walker they come from different nodes (the Subscript vs
  the base `Identifier::do_eval`). `Chunk::locs` is keyed by pc, so it can
  carry only one of them, and the VM reported the whole subscript for every
  store form; the CHAIN stores, whose per-step carets live in `chain_locs` and
  which therefore record NO `locs` entry, reported **no location at all** — a
  backtrace reading "line 0". The fix is a SECOND pc-keyed table,
  **`Chunk::base_locs`** (bytecode.h, `base_loc_at`), fed by
  `CgInstr::base_node_idx` which the emit sites set through
  `add_base_node(kind, base)` — a no-op for a non-global base, so the table
  stays sparse. **When you add a store-like op, give it a base caret**: the
  emit site has the base expression in hand from `as_container_base`, and it
  is one line. Full note: *docs/vm-ops.md*, `Chunk::base_locs`.
  **A user CALL op needs THREE (RULE 2, 2026-09-20):** the whole call
  (`locs`), its argument list (`base_locs` - an arity error), and the ONE
  ARGUMENT a bind coercion rejected (`Chunk::arg_locs`, one span per
  argument; the bind records the parameter index in `Exception::bind_arg`
  and every engine's call-site stamp selects on it - the JIT's at run
  time, in emitted code). Only a CALL-SITE bind records the index: a
  builtin callback's parameter index names no argument of the builtin
  call, so its coercion keeps the builtin's list. `docs/vm-ops.md`,
  `Chunk::arg_locs`; the record is *RULE 2, refined* in
  docs/jit-optimizations.md.
  **A COMPOUND store needs one more (RULE 2, 2026-09-25):** reaching the
  element carets the LVALUE (`locs` / its pool), the OPERATION (div0, a
  negative shift, a type error) the WHOLE `lv OP= rhs` - `Chunk::op_locs`.
  `apply_compound_op` marks such a loc-less throw `Exception::op_caret`,
  a store core must LEAVE it loc-less (never stamp its lvalue/step caret
  on it), and every stamp site selects on the flag (`vm_stamp_caret`, the
  JIT's `emit_exc_stamp`). A new store op with a compound form records
  `op_node_idx` (`add_op_node`) and stamps through `vm_stamp_caret`.
  `docs/vm-ops.md`, `Chunk::op_locs`.
- **Context keywords**: `break`/`continue`/`return`/`rethrow` outside their
  valid context (gated by `pFlags` in `pStmt`) raise a clear `SyntaxErrorEx`
  ("... only allowed in a loop", etc.), not a generic "unexpected token".
- **Not-callable vs undefined**: a var used as a callee is excluded from
  auto-const promotion (`prescan_blocked` blocks `CallExpr::what`), so calling a
  defined non-function reports `NotCallableEx`, not a bogus "undefined var".
- **Uncaught user exceptions** print their throw-site loc + caret and their
  payload struct (`errfmt.cpp`'s `ExceptionObject` handler renders
  `get_data()` via `to_string`). The payload struct references its
  `StructTypeDef` (owned by the AST), so `main` (`mylang.cpp`) declares the
  `root` AST **outside** the `try` — unwinding must not free the def before the
  catch handler renders the value. **A struct thrown during the PARSE** (a
  folded `pure` call) has no `root` to keep it: the statements parsed so far
  die as it unwinds, so `pBlock` replaces the payload by its rendering
  (`freeze_exception_payload`) while every enclosing block is alive - it
  was a heap-use-after-free in main's render (2026-10-11). **⛔ pBlock's
  catch is the SECOND net; the first is where the exception LEAVES THE
  CONSTANT EVALUATION (2026-11-16):** `do_func_call`'s catch (eval.cpp)
  calls `freeze_exception_chain` when the call was made in a const
  context by the compiler itself - its caller's context is inside no
  function invocation (`ctx_in_function`), so no script `try` can still
  handle the struct - before ANY node the compiler holds has died. By the
  time pBlock's catch ran, a parse function's local could already be
  gone: `var x = (pure func() { struct E { int n; } throw E(1); })();`
  freed the literal owning `E` on the way, and pBlock's own freeze read
  the freed definition. The same freeze covers a fold in the OPTIMIZERS
  (AutoConst runs a constant call; ef903383 and its follow-up stopped
  `fold_block` and a decided `if` from freeing statements during the
  unwind, and this makes the report independent of what a future fold
  holds in a local). A call a RUNNING function made is never frozen: a
  `try` in that function may catch the struct and read its fields.
- **Backtrace frames are LAZY (2026-07-18 profile #3).** A captured
  `BacktraceFrame` holds `{const FuncDescriptor *desc, Loc call_site}` — NO
  strings; `format_backtrace` stringifies from the program-lifetime
  descriptor at RENDER time, so a CAUGHT exception (backtrace never shown)
  allocates nothing per frame (13% of the exception benches was that
  malloc churn). The eager string form survives for the INLINE (virtual)
  frames (their sources are AST-owned) and for a capture DURING CONST-EVAL
  (`do_func_call`'s catch passes `ctx->in_const_eval()`): a compile-time
  pure-fold can run a THROWAWAY clone whose descriptor dies with the fold
  while the early-failure rule propagates the exception — a lazy frame
  would dangle (ASan-caught during development). `vm_execute` (the
  harness/REPL entry) RETAINS its VmPrograms in a session-static list for
  the same reason: descriptors must outlive any exception's render.
  RuntimeException also carries **ML_POOL_NEW_DELETE** (profile #4) —
  inherited by every subclass, so the VM signal-path's make_unique/clone
  exception objects come from the pool (a C++ `throw X` value still uses
  the EH runtime's own allocation).

- **Backtrace.** `Exception::backtrace` (a `vector<BacktraceFrame>`, `errors.h`)
  is filled as the exception unwinds: `do_func_call`'s `catch (Exception &)`
  records each frame innermost-first, capturing the function's name+params **as
  strings** (the AST is torn down during unwinding, before the top-level handler
  runs; the name is `FuncDeclStmt::display_name` when set — a specialization
  clone's original name — else `id`) plus the *call site* (the `CallExpr`'s loc,
  passed as `do_func_call`'s
  `call_site`). `format_backtrace` (`backtrace.cpp` / `backtrace.h`) renders it:
  frame `[0]` is the innermost (its line = the error site, `loc_start`), each
  deeper frame's line is where it called the next, and a synthetic `main()` is
  the bottom. Two passes: pass 1 builds each `name(params)` (param list
  truncated to ~60 cols as `name(p1, ..., ...)`, the name never cut) and finds
  the widest; pass 2 zero-pads frame numbers to a common width (only when >9
  frames) and right-pads the name column so `at line N` aligns. It is a plain
  function so tests can format synthetic/real backtraces and assert on them.
- **Inlined (virtual) frames.** For function inlining, a node spliced from an
  inlined body carries an `InlineCtx` "inlined-at" chain
  (`Construct::inline_ctx`); `flush_inline_frames` (`backtrace.cpp`) appends one
  `BacktraceFrame` per chain element so the physically-absent inlined calls
  appear. It is flushed at two error-path points, both keyed off
  `Exception::inline_origin_emitted` (not the loc once-guard, which many errors
  pre-satisfy): `Construct::eval` at the innermost node (an error *inside*
  inlined code) emits the chain once and sets the flag, and `do_func_call`'s
  catch (a real call made *from* inlined code) flushes the call-site chain
  unconditionally and sets the flag so the enclosing `CallExpr` doesn't re-emit.
  The flag describes the frame the exception is CURRENTLY in, so recording a
  physical frame (`Exception::push_frame`, every engine's one entry point)
  resets it - otherwise a callee's virtual frame suppresses its caller's
  (#38 repro B). **The VM reads the chain per OP, and an op whose carets
  live in a POOL has no node to read it from** (#38 repro C): such an op
  INHERITS the chain of the innermost node it was compiled for
  (`CgInstr::inl`, stamped by the six `compile_*` dispatchers and
  `gen_stmt`) - which is what the tree-walker's per-ancestor
  `Construct::eval` flush amounts to. A new codegen entry point that
  compiles a node outside those dispatchers must stamp it too, or its
  pooled ops drop the frames. `format_backtrace` is untouched. See
  `plans/archived/function-inlining.md`.
  **⛔ AN INLINED CALL'S VALUE USED AS AN OPERAND CARETS THE CALL (#68,
  2026-11-20).** The expression engine's spliced body stands where the
  call stood, so an error the ENCLOSING operation raises about it - the
  divisor of a division by zero, the operand of a type error - took the
  body's span (`100 / sq(x - 2)` careted `x * x` inside sq, and the
  tree-walker printed `inv(x) at line 1`), and the VM's boxed op, whose
  node WAS the operand, took the body's inlined-at chain too (an extra
  `sq(x)` frame). The spliced root now carries its call
  (`Construct::inline_call`, the splice's `InlineCtx`, which gained
  `call_end`), and `inline_operand_span` turns the operand's span into
  the call's at every place an operation carets its operand: the
  boxed ladder (`num_binop_loc`, `Expr02`), the typed division and
  modulo, and codegen's recorded caret. A boxed `BinOpV` / `CmpV` /
  `UnaryV` takes the CHAIN node for its chain and the operand as its
  loc twin (`loc_node_idx`), as the typed ops already did. Not a chain
  DEPTH test: the inliner re-tags a substituted argument at every
  splice, so its chain can be deeper than its parent's without being a
  call. Pinned by `tests/backtrace/inlined_operand*.my` (both fail on
  the previous build).
- **Tests** pin caret spans via the `test` struct's
  `ex_col`/`ex_line`/`ex_col_end`/`ex_line_end` (each checked only when nonzero;
  see the "err loc:" tests in `tests.cpp`); the "backtrace:" `extra_checks`
  cover the formatter (including synthetic inlined-frame reconstruction).

## The interactive REPL

`mylang` with no FILE/`-e` on a TTY (or `--repl` to force it off a TTY, for
testing) runs the REPL (`run_repl`, launched from `mylang.cpp`). Full design +
status: `plans/archived/repl.md`. Four TUs, split so the logic is
headless-testable behind a thin terminal shell:

- **`repl.{h,cpp}` — `ReplEngine`**, the headless evaluation core. Holds the
  persistent interpreter state: a persistent **const-eval `EvalContext`** + a
  persistent **runtime global `EvalContext`** (both roots, so they auto-load
  the builtins) + the **retained input ASTs** (`vector<unique_ptr<Construct>>`
  — never freed, so a prior pure func / struct / kept const stays valid and
  foldable for later inputs) + the ever-growing source `lines` (for error
  carets). `eval_input(src)` parses against the persistent const ctx with
  `pBlock(pc, 0, /*push_const_scope=*/false)` (so top-level consts/pure-funcs/
  structs survive — the parser drops a const *scalar* decl, but its *value*
  lives in the const ctx, which is what folding reads), then evaluates each
  top-level statement **directly in the persistent runtime ctx** (no fresh
  Block context/frame — that's why state persists and a redeclaration can
  rebind), capturing `print` output (via a `cout` rdbuf swap) and echoing the
  last value as `=> ...` (pretty-printed - see the value model). A `none` result
  is normally suppressed (a decl, `print`, `if`/loop, void call), **except** when
  the last statement is a plain VALUE LOOKUP - a bare variable, a member/
  subscript access, or the `none`/`null` literal (`repl_echo_none`) - so
  `nn`/`none` echo `=> <none>` while `print(x)`/`func f(){}` stay quiet.
  **The shape is read off the input's TOKENS** (`repl_value_lookup`), the
  node only locating the statement: by echo time the tree is folded, and a
  void call `w()` folded to a `none` literal looked exactly like a written
  `none` (it echoed `=> <none>` until 2026-10-10). Errors
  are caught per input and the loop
  continues — **including a lexer error**: the lexer can throw
  (`InvalidTokenEx`, e.g. `2_`, or an unterminated single-line string), so every
  REPL lex site is guarded — `do_eval`'s lex runs inside the parse `try` (it
  reads the persistent `lines`, so the error's view stays valid for the caret),
  `is_incomplete` catches and reports the input *complete* (a bad token is a
  definitive error, not an input awaiting more — never let it escape the
  `Submitter`, which would crash the raw-mode editor), and the inspection
  meta-commands lex inside their own `try`. `InvalidTokenEx` now carries a `Loc`
  so it renders a caret like every other error. The whole-program optimizers
  (`resolve_names`/inliner/`infer_types`/`specialize_types`) are **not** run per
  input yet (see "deferred" below), so top-level names are map-based globals.
  - **Inputs auto-terminate** (`repl_auto_terminate`): you don't type `;` at a
    prompt. Per physical line a `;` is appended unless the line is empty/
    comment-only, ends inside an unclosed `(`/`[`, or ends on a continuation
    token — and a `{` is classified as a statement **block** vs a dict
    **literal** by whether the previous token expected a value, so a multi-line
    func/if body gets interior `;` but a multi-line dict does not.
    **Multi-line-string/comment aware:** `repl_scan_line` tracks an
    `in_string`/`in_comment` state across physical lines and returns each line's
    `[code_begin, code_end)` span (the part NOT inside a string/comment); a line
    wholly inside one is passed through verbatim with no `;`, and only the code
    span is lexed for the bracket/continuation logic (so it can never hit an
    unterminated token). A multi-line string that **closes** at the start of a
    line is itself a value, so the statement can be terminated there even with
    no following code token (`closed_string`); a line that **opens** one that
    continues gets no `;` (`open_at_end`). **The `;` goes where the CODE
    ends**, after its last character and before a trailing `#` comment
    (appended to the line it was INSIDE the comment, so the statement ran on
    into the next line), and **a block `}` right after a value** (the
    `open_value` state, which spans lines) gets that statement's `;` in
    front of it - `if (c) { print(3) }` had no `;` before its `}`, since
    only line ends were terminated. **And no `;` follows a block `}`
    whose next code line starts with `else` / `catch` / `finally`**
    (`next_continues`): a chain written `}` / `else {` on two lines, as
    a script may. **Nor after a statement HEADER** - the `)` of an if /
    while / for / foreach / catch or of a function's parameter list
    (`func f(`, `func (`, `func [c] (` - `repl_header_paren`; a `'H'`
    entry on the bracket stack, so a header spanning lines works), a
    trailing `else` / `try` / `finally`, or `struct NAME` / `class NAME`
    - and `is_incomplete` keeps such an input open
    (`repl_ends_in_header`): a `;` there gave the statement an EMPTY body
    and ran the next line on its own, so `if (k == 2)` / `print(x)`
    printed whatever k was and `while (n < 2)` / `n++` never ended
    (2026-11-07), and a function or a struct with its `{` on the next
    line had no body (2026-11-14). **The operators a line ending in
    keeps going are ONE set, `repl_continuation_op`**, which both the
    `;` insertion and `is_incomplete` ask (the latter kept its own copy,
    which missed `?`, `??`, `?.` and `:`).
  - **A chain the next line may continue stays open (the Joiner,
    lineedit.h):** `ReplEngine::may_continue` - the input ends with the
    `}` of a top-level `if` / `else if` / `try` / `catch` block that
    spans lines, or with an `if` whose last branch is a BRACE-LESS
    statement on a later line (`brace_less_if_open`, read off the
    terminated text) - keeps the editor open, a new line at the END of the
    buffer; an empty line submits (the editor drops it). The cooked reader
    reads ONE line ahead instead and keeps it (`carry`) for the next
    input when `continues_chain` says it is not an `else` / `catch` /
    `finally`, so piped input groups exactly as before otherwise.
  - **`EvalContext::allow_redeclare`** (set only on the REPL global scope) makes
    a re-declaration rebind the global instead of throwing `AlreadyDefinedEx`
    (the script rule is unchanged — the resolver still catches same-scope dups
    at compile time). **`pBlock`'s `push_const_scope`** flag (default true) is
    the const-ctx analogue. **Gotcha:** the lexer stores `string_view`s into the
    source lines, so all lines of a multi-line input are appended to `lines`
    *first*, then lexed from the stable buffers (growing-while-lexing dangles
    earlier tokens — an ASan-caught UAF).
  - **Meta-commands** (`eval_input` dispatches a leading `:`): `:tree <code>`
    (parse + serialize, non-committing — parsed with `push_const_scope=true` so
    prior consts fold but new decls land in the popped scope), `:analyze
    <code>` (the colored optimization view), `:source <file>` (split into
    complete units via `is_incomplete` and replay each through
    `do_eval(echo=false)`), `:help [topic]` (the documentation system,
    `replhelp.cpp`), `:trace [<cat>...] on|off` (toggle the diagnostic
    tracer), `:globals` (a table of every global — vars/consts/funcs/structs —
    with its inferred/declared type, merging the runtime scope with the const
    context so folded const SCALARS still appear; a CLONE's row says what it
    is for - a template instance its inferred parameter and return types, a
    `name$sN` specialization the values in `FuncDeclStmt::spec_args`, which
    `build_specialization` records and the `specialize` trace prints too),
    `:type <expr>` (a committed
    global's inferred static type via `ReplInfer::global_type`, else the
    runtime structural type of the expression evaluated in a throwaway child
    scope), `:show <function>` (the optimized-AST decompiler, `coderender.cpp`
    — renders the function and its `<name>$N` clones as synthetic code),
    `:quit`.
  - **`completions(buf, cursor)`** — Tab candidates: keywords + builtins + REPL
    globals (`EvalContext::collect_symbols`), or a struct value/type's fields/
    consts right after `base.`.
- **`lineedit.{h,cpp}` — the hand-rolled, IRB-style multi-line editor.** A
  **pure `LineEditor`** core driven one byte at a time via `feed()`: the edit
  buffer **holds embedded newlines** (a multi-line block) and the cursor is an
  offset with a 2-D view (`cursor_row`/`cursor_col`). **Enter SUBMITS only when
  a `Submitter` callback says the buffer parses complete**, else inserts a
  newline + auto-indents by bracket depth (`newline()`); **UP/DOWN move within
  the block** (same column, prev/next line via `move_up`/`move_down`) and fall
  through to history only at the first/last line; **Home/End and the kill keys
  are line-relative** (`line_start`/`line_end` — including the `ESC[1~`/`ESC[4~`
  variants). With no `Submitter` set it is the old single-line behavior, so the
  feed-based unit tests are unchanged. It emits no output and touches no fd, so
  it is unit-tested with raw byte scripts (assert `buffer()`/`cursor_row()`/
  `cursor_col()`). `read_line` is the only non-pure part: termios raw mode via
  an RAII guard, byte-at-a-time read, and the **2-D repaint** (each logical line
  under its `>>`/`..` prompt, the cursor positioned in two dimensions, the prior
  block cleared) — it assumes each logical line fits the terminal width (no
  soft-wrap). Off a TTY it accumulates physical lines until complete. History
  stores whole logical inputs, so UP recalls an entire block.
  - **Inline autosuggestion (PowerShell-style ghost text).** A `Suggester`
    callback (`std::function<string(const string&)>`) returns a full suggested
    line for the current buffer; `LineEditor::suggestion()` returns the un-typed
    **remainder** — but only when the cursor is at the end of a **single-line**
    buffer that the suggestion strictly extends (so the 2-D renderer never has
    to draw a multi-line ghost, mirroring PowerShell hiding the prediction once
    the cursor leaves the line end). `read_line` renders that remainder in dim
    gray (`\033[90m…\033[0m`) just past the cursor and repositions the cursor to
    its start; **Right-arrow / `Ctrl-F` at the line end accept it**
    (`accept_suggestion`: append the remainder; returns false otherwise so the
    key falls back to moving the cursor right). `read_line` wires the suggester
    to the **completer** (the same source as Tab: current variables, builtins,
    keywords - NOT history; history is `Ctrl-R`'s job): it completes the
    identifier ending the buffer with the shortest matching candidate's
    remainder. Enabled only when **color is on** (the ghost must be visually
    distinct; `NO_COLOR`/no-TTY get none). An un-accepted ghost is **erased on
    leaving the line** (`move_below` emits a clear-to-EOL when `suggestion()` is
    non-empty - which is only ever a single-line, cursor-at-end buffer, so it
    hits exactly the ghost), else the committed line would show it (`ar` + dim
    `ray` reading as `array`). The
    pure core is unit-tested with a synthetic suggester (`suggestion()` +
    accept); the gray rendering lives in `read_line` (untested, like the rest of
    the TTY shell). A navigable dropdown completion menu is still deferred (see
    `plans/archived/repl.md`).
  - **Reverse history search (`Ctrl-R`).** `class HistorySearch` (lineedit.h) is
    the **pure** analogue of `LineEditor` for searching: a query + a ranked,
    de-duplicated match list + a selected index, driven by `feed()` one byte at
    a time (Up/Down or Ctrl-P/N move the selection, Ctrl-R cycles to the next
    match, Enter → `accept`, Ctrl-G/Ctrl-C → `cancel`, Backspace/printable edit
    the query). Ranking is `fuzzy_score(query_lc, cand)` — a case-insensitive
    **subsequence** match scored by contiguity (gap-0 runs win big), word-
    boundary/camelCase hits, and a length tie-break; `INT_MIN` == no match; an
    empty query matches all with score 0, ordered by **recency** (a
    `stable_sort` over the newest-first deduped list). `read_line` reads the raw
    `Ctrl-R` byte (the editor never sees it) and renders a **bordered pane ~⅓
    the screen high** below the input: a rounded box whose **top edge is the
    search box** (`search: <query>` + an `N matches` count), over the live
    result rows best-first, the selected one a full-width reverse-video bar and
    the **matched query letters bolded** in every row (`fuzzy_match_positions`,
    the same greedy scan as `fuzzy_score`). The border is rounded UTF-8
    box-drawing when the locale is UTF-8 (`unicode_ok`), an ASCII fallback
    (`+ - |`) otherwise — emitted as explicit UTF-8 *byte escapes* so the source
    stays pure ASCII; each glyph is one display column, so the row-width math is
    in columns, not bytes. A lone `Esc` (distinguished from an arrow burst via a
    `byte_ready` select-timeout) cancels. Geometry is scroll-safe (reserve lines
    by printing newlines then moving back up; `term_size` via `TIOCGWINSZ`); on
    exit the pane is erased and the cursor returns to the input's first row.
    **Enter LOADS** the selected command into the editor (it is not auto-run).
    The scorer, match-position, and state machine are headless-tested
    (`histsearch:`); the pane rendering is in `read_line` (untested TTY shell,
    verified over a pty).
  - **Bracketed paste.** `RawMode` enables it (`ESC[?2004h`, off on exit), so
    the terminal wraps a paste in `ESC[200~ .. ESC[201~`. `LineEditor::feed`
    recognizes the start marker (in `csi_final`, `esc_params == "200"`) and then
    **swallows bytes verbatim** into `paste_buf` until the end marker - never
    interpreting them as keystrokes (a pasted newline doesn't submit, a Tab
    doesn't complete). On the end marker it calls `apply_paste`, which inserts
    the block as inert text **re-indented to the editor's brace-depth style**
    (`indent_depth`, shared with `newline()`): each line's own leading
    whitespace is dropped and replaced by 2-spaces-per-level, a line opening
    with a closing bracket dedents, and the first line is kept verbatim only
    when it continues a non-empty line (`cursor_col() != 0`). Safe because
    MyLang whitespace is purely cosmetic. `pasting()` lets `read_line` skip the
    Ctrl-R interception and per-byte repaints mid-paste; the normal `repaint`
    then re-renders the block syntax-highlighted. The re-indent + insert is
    headless-tested (`lineedit:` bracketed-paste cases); the mode toggle is in
    `read_line`.
- **`highlight.{h,cpp}`** — `highlight_line`, a self-contained scanner (NOT the
  lexer; tolerates mid-edit input) that wraps keywords/strings/numbers/comments/
  type-words in ANSI color, preserving the bytes exactly otherwise. The two-arg
  `highlight_line(src, int &state)` threads an `HlState` (`HL_NONE`/`HL_STRING`/
  `HL_COMMENT`) across lines, so a string or `/* */` block comment is colored
  **across rows**; `read_line`'s repaint carries that state row to row (the
  one-arg form is the stateless wrapper for isolated lines). The `read_line`
  highlight callback type is `string (*)(const string &, int &)` accordingly.
- **`errfmt.{h,cpp}`** — `format_exception`/`dump_loc_in_error`, the
  per-exception-type caret/backtrace rendering, factored out of `mylang.cpp`
  (parameterized by an `ostream` + the source `lines`) so the file driver and
  the REPL share it.
- **`replhelp.{h,cpp}`** — `repl_help(topic, color)`, the `:help`
  documentation system: a self-contained STATIC database (no interpreter
  state) of every builtin (`{name, category, signature, summary, long?}`) and
  of the language features — surface (values, vars, control, functions,
  arrays, dicts, strings, structs, exceptions, the type system) *and* the
  optimization passes (const-fold, auto-const/pure, inlining, specialization,
  template instantiation, M8, flat arrays, CSE, COW), each with a syntax
  sketch + prose and a pointer to its `:trace` category. `:help` overview,
  `:help builtins[/<cat>]`, `:help <builtin>`, `:help language`,
  `:help <category>`, `:help <feature>` all route through `repl_help`, plus a
  **commands DB** (`:help commands`, `:help <command>`) documenting the REPL
  meta-commands themselves. A leading `:` is stripped and means "this is a
  command" (`:help :trace`); a bare topic resolves builtin → command →
  language-category → feature, and when a builtin and a command share a name
  (`trace`/`type`/`globals`) the builtin entry shows with a pointer to the
  command. Feature ids are kept distinct from category ids. The trace category
  list (names + descriptions) has one source of truth, `trace_categories_help()`
  (`trace.cpp`), rendered as an aligned bullet list by `:trace help` and the
  `trace`/`:trace` entries alike. Pure/headless, so it is unit-tested (`replhelp:`
  extra_checks). See `plans/archived/repl-introspection.md`.
- **`coderender.{h,cpp}`** — `render_func_code(fn)` /
  `render_construct_code(c)`, the optimized-AST **"decompiler"**: it unparses
  the FINAL tree (after parse/fold/inference/`resolve_names`/`specialize_types`)
  back into synthetic MyLang-like code, so you see what actually runs — dead
  code gone, folded consts as literals, inlined call bodies spliced in
  (annotated `inlined f`), flat-array element types as `array<int>`,
  typed-scalar/annotation hints as the var's type. A precedence-aware
  expression printer + statement walker (best-effort, NOT round-trippable).
  **Its expression renderer is an EXHAUSTIVE switch over `ConstructType`
  with no `default`**, so a new node kind is a build error
  (`-Werror=switch`) until it is given a rendering - the dynamic_cast ladder
  it replaced ended in a comment naming the node, which is how `break`,
  `continue`, `throw`, `rethrow`, a lambda value and a multi-assignment
  target rendered as `/* BreakStmt */` and friends. Only a statement kind in
  an operand position (which no tree builds) keeps that comment. A function
  with no name renders as the lambda expression `func [caps] (params) ...`,
  wherever it appears. A float renders with the fewest digits that read
  back as the same double (`fmt_float`; `%g` kept six), inside a baked
  constant too: `Renderer::value` writes a LiteralObj's value in its print
  form but for the floats. Backs the `show(f)` builtin
  (a **dev-only** builtin — see the reflection-builtins note below; reserved in
  scripts) and the REPL `:show <name>` (which also renders the `<name>$N`
  clones). It
  reads literal values via the public `ival()`/`fval()`/`bval()`/`strval()`/
  `literal_value()` accessors on the `Literal*` nodes. `render_func_code` takes
  an optional per-param inferred-type list: `:show` passes
  `ReplInfer::func_param_types` (the instance's `FuncInfo::params` types,
  empty for an un-instantiated template), so a template instance renders
  `int func dot$0(int x, int y)` (param **and** return types, via
  `func_param_types`/`func_return_type`) while the base shows untyped
  `func dot(x, y)`; the `show()` builtin (no persistent inferencer) renders
  AST-hint types only. `show()` / `:show` also accept an **expression** (not a
  function): `render_construct_code` renders its optimized tree
  (`:show 2 + 3 * 4` → `14`; `:show <expr>` parses + `resolve_names`'s the arg
  non-committing). `:show` output is **syntax-highlighted** via `highlight_line`
  (extended to color C-style block comments and treat `$` as an id char — the
  `f$0` names). See `plans/archived/repl-introspection.md`.
- **`trace.{h,cpp}`** — the **diagnostic tracer** ("MyLang's mind"): a per-
  category bitmask (`TraceCat`: infer/inline/specialize/template/autoconst/
  autopure/arrays/fold) in `g_trace_mask`, the hot guard `trace_enabled(c)`,
  and `trace_emit(c, indent, msg)` to a swappable sink (default `&std::cerr`).
  The `TRACE(cat, indent, msg)` macro builds `msg` ONLY when the category is on
  — so the guarded emits sprinkled at optimizer decision points (inferencer
  `commit_round`/finalize, and — Pillar 3b — the resolver's inliner /
  auto-const / auto-pure / specializer, the array-hint and fold sites) cost
  one mask test when off. Control surface (both, builtins-first): the
  `trace()`/`traceoff()`/`tracing()` builtins (`builtins/reflect.cpp.h`) and
  the REPL `:trace [<cat>...] on|off` meta-command. The REPL points the sink at
  its per-input capture stream (a `TraceSinkGuard` in `do_eval`) so an enabled
  trace narrates into the REPL output just above the result (and is testable);
  a script leaves it at `cerr` so trace never corrupts stdout. OFF by default,
  so scripts/tests are unaffected. See `plans/archived/repl-introspection.md`.

`run_repl` (in `repl.cpp`) drives it: history loaded/saved to
`~/.mylang_history`, colors gated on a TTY + `NO_COLOR` (passed into the
engine via `ReplEngine::set_color`, since the engine is headless and the
meta-commands `:help`/`:analyze`/`:show` would otherwise auto-detect stdout
and bake ANSI escapes into the returned string — breaking `-rt`'s substring
matches when stdout itself happens to be a TTY), Ctrl-C drops the
current input, Ctrl-D at the prompt exits. The editor owns multi-line
continuation (its `Submitter` wraps `ReplEngine::is_incomplete`, treating a
leading-`:` meta-command as always complete), so `run_repl` reads one whole
logical input per `read_line` — no per-line accumulation loop. **A function or
struct can be REDEFINED at the prompt** (the edit-and-resubmit workflow):
`EvalContext::allow_redeclare` is set on *both* the runtime and const scopes
(structs/pure funcs register in the const ctx at parse time), and the
`FuncDeclStmt`/`StructDeclStmt` eval paths erase-then-rebind under it instead of
throwing `AlreadyDefinedEx`. A plain `var`'s TYPE still sticks (the inferencer's
job — the type-commitment above; `:undef` resets it). **Redefining a function
GCs its now-orphaned template/spec instances** (`gc_redefined_instances` in
`do_eval`): an instance (`f$0`) created only by a throwaway top-level call
(`f(1,2)` at the prompt) is removed from both scopes + the inferencer when its
base `f` is redefined, so `globals()`/`specializations(f)`/`:show f` stop
showing it; an instance still **consumed by a function body** is kept (else
calling that function would break). "Consumed" is tracked soundly in the
inferencer: `collect_calls` carries an `in_func` flag (a call below a
`FuncDeclStmt` in the complete `for_each_child` walk), and `instantiate_round`
sets `FuncInfo::has_func_consumer` when it redirects an in-function call to the
instance; `ReplInfer::instance_has_consumer` exposes it. Only instances present
*before* the input (so not the new ones it just created) and whose base name
this input redefined are candidates.

**Faithful per-input pipeline.** `do_eval` runs the REAL pipeline on each input
(after parse): `ReplInfer::check_input` (type inference + checking) →
`resolve_names(..., repl_mode=true)` → `specialize_types` → eval. So the REPL is
the true interpreter — flat arrays, M8 specialization, inlining, slotted nested
locals all happen and are inspectable (`:analyze`).
- **`ReplInfer`** (`inferencer.{h,cpp}`) is a persistent `Inferencer`: the
  one-shot `run()` is factored into `setup()` (once) + `infer_one(root)`
  (per root), and `infer_input(root)` runs `infer_one` then marks this input's
  new `TypeSym`s/`FuncInfo`s **`pinned`**. A `pinned` symbol is a committed
  global: the fixpoint (`reset_round`/`commit_round`/finalize/the `enforce_*`
  passes) **skips** it, and `contribute()` instead **checks** an assignment is
  assignable to its committed type — the cross-input **type commitment** (`var
  x = 3` then a later `x = "hello"` is a `TypeMismatchEx`, "has type" for an
  inferred commit vs "is declared" for an annotated one). All `pinned` branches
  are no-ops in the one-shot path, so scripts/tests are byte-identical. A
  rejected input rolls back (`infer_input` restores the global scope + pins the
  half-built syms). **So does one a LATER stage refuses:** the optimizers can
  RAISE (a constant call folded at compile time - `h(0)` dividing by zero is a
  script's compile error), and `do_eval` catches that, reports it and calls
  `ReplInfer::reject_input()`, which restores the same snapshot
  (`Inferencer::last_input`: the global scope and the template-instance
  cache, so a later input cannot reuse an instance like `h$0` by name that
  was never bound). It escaped `do_eval` until 2026-10-10 and ended the
  session - and `main` rendered a thrown struct after `~ReplEngine` freed its
  definition (a use-after-free). **A refused input must leave NOTHING
  behind, and three places used to keep part of it:** the struct tables
  (`struct_by_name` / `declared_structs` are in the snapshot -
  `check_opt_struct_fields` re-checks every declared struct per input, so
  one refused struct refused every later input); the committed SYMBOL of a
  redefined function or struct (`declare_funcdecl` / `declare_structdecl`
  bind a FRESH `TypeSym` over a pinned one, `redeclare_fresh` - rewriting
  the pinned object in place survived the scope restore, so a refused
  `func f` ran from then on); and the PARSER's commits to the persistent
  const context (`ConstSnapshot` in repl.cpp, restored on a parse, type or
  optimizer refusal - a refused `pure func`, const or struct stayed what a
  later input folded or resolved). It restores every saved binding's VALUE
  in place: telling a rebound slot by its map node's ADDRESS passed in the
  debug build and failed in an optimized one, whose allocator handed the
  erased node straight back to the redefinition. **An input that FAILS
  WHILE RUNNING is half-committed on purpose** - the statements that
  completed keep their run-time bindings - so the type side must match:
  `ReplInfer::forget_unbound` gives back each global the input (re)bound
  that no COMPLETED top-level statement declared (`repl_declared_names`),
  or a committed type stood for a name the run never defined (`var dyn? q
  = nope()` failed, and `q.v` was refused as a possibly-none base instead
  of "Undefined variable 'q'"). **An uninitialized `var a;` commits as
  `dyn?`, not `none`** (`pin_new`): a script infers a plain `var`'s type from
  later uses (`var a; a = 3` → `int?`; a conflicting `a = "x"` is an error),
  but the REPL
  commits each input before seeing the next and so cannot defer — a `none`
  commitment would reject *every* later assignment (`a = 1`), so an
  unconstrained, un-annotated, non-`dyn`/non-param var is committed `opt dyn`
  (it accepts any future assignment). This is a deliberate REPL-vs-script
  divergence (the REPL can't see the future). The **`:undef <name>`**
  meta-command
  (`Impl::cmd_undef`) erases a global from the runtime + const scopes and calls
  `ReplInfer::undef_global` to drop its committed type, so a later `var x` of a
  new type is fresh. REPL redeclaration is **not** a feature: a re-declared
  global hits the type-commitment check, and `:undef` is the way to change a
  global's type. (There is no `undef` *builtin* — a script's symbols are fixed
  slots at compile time, so `undef` is a REPL-only convenience; a script just
  re-defines a name.)
- **`resolve_names`'s `repl_mode`** keeps EVERY top-level decl in the map as a
  persistent global (never slotted into "main", never auto-const-promoted — the
  open-world soundness point); nested function locals slot/inline/specialize
  normally. `eval` runs the input's elems directly in the persistent global
  scope, so globals persist and nested calls build their own frames. **The
  top level still gets a FRAME when the inliner gave it slots**: a call
  inlined into a top-level statement takes its argument temps (`$a0`) and
  its callee's locals as new slots of main's frame (`root->slot_count`),
  which a script's root `Block::do_eval` builds - so `do_eval` builds one
  for the input's run (until 2026-10-10 it did not, and such a call read
  "Undefined variable '$a0'").
- **`render_analysis`/`anno_code`** moved from `mylang.cpp` to `analyzer.cpp`
  (an `ostream` param) so `-a` and `:analyze` share one renderer.

**Tests:** all headless. The **`repl:`** tests drive ONE `ReplEngine` through a
sequence of `(input, expected-substring)` steps, so the persisted global scope
AND the cross-input type commitment / `:undef` reset / per-input optimizers are
exercised; the **`lineedit:`** / **`highlight:`** `extra_checks` feed byte
scripts / strings to the pure cores. Only `read_line`'s few syscalls are not
unit-tested. **Not built:** an IRB-style dropdown completion menu, and the
Windows raw-input backend (the editor is termios-only; on Windows the REPL
falls back to line-at-a-time input).

## Testing an AST TRANSFORM (the differential does NOT cover it)

> **⛔ THE TREE-WALKER-vs-VM DIFFERENTIAL CANNOT VALIDATE AN AST
> TRANSFORM.** A transform that rewrites the tree (LICM, the slice hoist,
> the counted-loop rewrite, M8, inlining, auto-const, DCE) runs BEFORE
> either engine sees the tree, so both engines faithfully execute the same
> WRONG tree and agree perfectly. The project's main correctness net is
> blind here by construction. This is not hypothetical: subscript LICM
> shipped with a real bug in its first version and the 1481-test
> differential was fully green on it.

**The only oracle is the same program with the transform OFF.** Hence the
per-pass kill switches (`OptPass` / `g_opt_disabled`, inferencer.h; CLI
`--no-opt licm,slice-hoist,for-range,typed,all`) - the same-binary A/B
lever the JIT has as `-nj`, one layer up. Three nets use them, and a new
AST transform joins **all three** on the day it is written:

1. **`opt_layer_equivalence` (`-rt`)** - a corpus run through EVERY
   single-pass-off configuration, plus the all-off one - and the
   inliner's own switch `-ni`, alone and with all passes off - on BOTH
   engines, requiring identical stdout AND identical exception behaviour. A
   divergence names the pass and the layer. Give a new transform a bit in
   `OptPass`, a case in the corpus, and cases for whatever its gates
   REFUSE (a refusal that silently stops refusing is the dangerous
   direction).
2. **`tests/nested_fuzz`** - its `noopt` engine (on by default) re-runs
   each random deep-nested program with every transform disabled, on both
   engines. Random programs hit gate COMBINATIONS no hand-written case
   covers.
3. **A shape test** (`hoist_subscript_shapes` / `hoist_slice_shapes`) -
   asserting the transform FIRED where it should and did NOT where it
   must not. Equivalence alone is satisfied by a transform that never
   fires.

> **⛔ AND PROVE THE TEST CATCHES THE BUG.** Write the test, then REINTRODUCE
> the defect and confirm it FAILS. The first version of the layer-equivalence
> corpus PASSED with the LICM bug put back - its case used a scalar element,
> which the pass skips, so it exercised nothing. A test for a bug you have
> not watched it catch is decoration. (Same rule as "prove the code ran" for
> a perf measurement, applied to correctness.)

> **⛔ THE VACUOUS-TEST TRAP: THE OPTIMIZER EATS YOUR TEST SHAPE.** The
> reintroduce-the-defect proof above keeps catching the SAME failure: a
> test whose shape never REACHES the code under test, because an earlier
> pass transformed it away - the test then passes with the defect in,
> vacuously. One session (2026-08-02) hit this FIVE times. Before writing
> any test of a VM/JIT/codegen path, defeat the known shape-eaters UP
> FRONT instead of rediscovering them one reintroduction at a time:
>
> 1. **A tail call `return f(x)` never reaches codegen as a call** - the
>    AST tail-inliner splices it first. Use `var r = f(x); return r;`.
> 2. **Const-folding deletes const-arg constructs at PARSE time.** A
>    literal-bounds slice of a const (`C[1:4]`) folds to a baked literal -
>    no live runtime slice exists; a 0-arg pure call folds away entirely
>    (no args == const args). Defeat with `runtime()` in an operand.
> 3. **A store/read must sit INSIDE a JIT-compiled run** to exercise an
>    emitted tier - a short literal array's single store never compiles.
>    Fill the array in a loop first, then exercise the shape.
> 4. **The "same" source can lower to a DIFFERENT op**: `a[i] = true` is
>    StoreElemInt, `a[i] = i < n` is StoreElemValue; `M[k][j]` fuses to
>    LoadElem2Int only when the pcs are adjacent, and LICM hoists the row
>    unless the outer index varies with the inner loop. Check `-vd` for
>    the opcode the test actually produces.
> 5. **Attribute counters PER SHAPE, never program-wide** - a decline
>    case's ordinary stores otherwise mask (or fake) the signal. And an
>    env-gated tool toggled by one test leaks into the next: save/restore.
> 6. **Const-ARG specialization eats "runtime" values derived from a
>    param.** `f(9)` specializes to `f$s0` with `n = 9` propagated, and
>    auto-const then folds a write-once local (`var z = n - n`) to a
>    LITERAL operand - so a test of a runtime-slot guard (a div-by-zero
>    divisor) silently exercises the emit-time literal path instead;
>    three divisor-guard cases were vacuous exactly this way. Defeat by
>    making the local write-TWICE (`var z = 1; z = n - n;` - blocked
>    from promotion), or by calling with a non-const argument.
> 7. **SHRINKING A BENCH TO PROBE IT CHANGES WHICH OPTIMIZATION
>    APPLIES.** 64_struct_create with `500000 * scale` replaced by a
>    literal `300` lowers its loop to the TOP-TESTED form, which C4e
>    refuses - so the probe showed H1 guards in `-vdj` that the real
>    bench does not have (a runtime bound gives the counted `for.step`
>    form, where C4e fires). A whole mechanism was nearly built for
>    that phantom. Keep the bound RUNTIME when probing a loop, and
>    diff `-vd` between the probe and the original before believing
>    the probe.
> 8. **A CALL is not a call by the time codegen sees it.** Testing what
>    an op does to a slot's DATAFLOW (a kill, a barrier, a liveness
>    edge) with `p = mk(i)` exercises nothing: a small callee is
>    inlined by the AST inliner or spliced by the bytecode inliner, and
>    the reads afterwards then read the INLINED BODY's own slot, not
>    the one the call would have written. C4d's KILL sabotage passed
>    against exactly this - 4 emitted guards either way. Use a shape
>    that survives to codegen (a plain `p = q` MoveV took the same
>    sabotage from 4 guards to 2), or check `-vd` for the op the test
>    actually produces.
> 9. **A call's FIRST descent never takes the emitted push** (#97 inc
>    2, 2026-09-19). The record high-water gate sends every call at a
>    new depth through the C++ tier; only a WARMED re-descent runs the
>    emitted site, its record-less fork and its -2 conveyance. So an
>    exception-path test whose callee throws on the first call
>    exercises the C++ tier only - which is how a warmed call's callee
>    frame rendered `[1] mid(n) at line 0` under BOTH `OFF=norec` and
>    the default, unseen by `norec_enum` (2272 first-descent programs)
>    and every corpus throw. Throw on iteration N > 1 of a loop
>    (`vm_warmed_throw_backtrace_parity`), and compare the BACKTRACE,
>    not just the exception type. A leaked REFERENCE on such a path is
>    invisible to every value check and to LSan (aliases never copy,
>    pooled objects are reachable): `refcount(x)` - the dev-only
>    instrument - read twice, asserting the DIFFERENCE grows by zero.
>
> The mechanical safeguards, both mandatory: an **EMITTED-code counter**
> (the `g_jit_store_fast` pattern - the helper's counter also counts
> declines, so it cannot prove the fast path ran), and the
> reintroduce-the-defect run, which is what catches whatever this list
> does not yet name. When it does, ADD THE NEW EATER HERE.

**A caret/backtrace check needs the same treatment**: an AST transform can
move a `Loc` without changing any value, so compare the rendered error
POSITION across layers too, not just the exception type.

## ⛔ THE TWO HARD LANGUAGE RULES (maintainer-set, 2026-08-08)

These are not guidelines. A change that violates either is wrong, however
much it wins on a benchmark.

### RULE 1 — THERE IS NO UNDEFINED BEHAVIOR IN MyLang. EVER.

Every program has a DEFINED outcome, decided either at **compile time**
(a refusal) or at **run time** (a specified value, or a thrown
exception). There is no third category. C and C++ answer "read an
uninitialized variable" with UB — an unpredictable value, no diagnostic;
that is explicitly one of the things this language exists to not do.

Concretely, when you find a construct with no defined answer, the fix is
ALWAYS one of:
 - reject it at compile time, or
 - give it a specified value, or
 - throw a specified exception at run time.

Never: "it happens to read 0", "it depends on the allocator", "the slot
holds whatever was there". A `none` sitting in a slot that inference
proved is an `int` is UB by this rule even though no memory is unsafe —
it was found printing `1` under the JIT, aborting `ML_VM_CHECK` under
`-nj`, and throwing `TypeErrorEx` in the tree-walker (see the brace-less
body note under *Invariants & hazards*).

### RULE 2 — AN OPTIMIZATION MAY NEVER CHANGE OBSERVABLE BEHAVIOR

`--no-opt all` + `-nc` + `-tw` at one end, and the full VM + JIT + every
transform at the other, must be **observably identical in every
respect** — printed output, the exception raised, the message, the
**caret span**, the **backtrace**, and the exit code. An optimization may
change exactly TWO things, both properties of the ENVIRONMENT rather
than of the program (maintainer-set, 2026-09-23):
 - **how long the script takes**, and
 - **how much memory it has** - for variables, big containers, and
   RECURSION DEPTH. A faster engine may also be a roomier one: the
   depth at which a runaway recursion overflows is unspecified and MAY
   differ between engines and configurations.

What may NOT differ is what happens when memory runs out: a recursion
that is too deep raises the catchable `StackOverflowEx`, in every
engine - never a crash. (The tree-walker, which recurses on the C
stack, is the one documented exception, README *StackOverflowEx*.)
So a test of overflow compares the OUTCOME, never the depth -
`driver_checks`'s *overflow* case masks the number.

This is stronger than "the tests agree", and it is the reason the
engine differential exists. It applies to:
 - the AST transforms (const-fold, auto-const/pure, inline, specialize,
   DCE, LICM, for-range, M8) — see *Testing an AST TRANSFORM*, whose
   `--no-opt` kill switches are the oracle for exactly this rule;
 - the engines (tree-walker vs VM vs VM+JIT);
 - the stored image (`.myv` must render errors identically to source).

Two violations of this rule have already been fixed and are the canonical
examples: **const-eval changed SCOPING** (`if (1) func g() {...} g();`
worked by default and threw under `-nc`), and **const-fold ignored a
name binding** (`func abs(x) { return 42; } print(abs(-1), abs(runtime(-1)));`
printed `1 42` — the same call resolving to two different functions).
Both were "the parse-time const evaluator has its own, wrong, notion of
what a name means". **Expect more of that shape and look for it.**

A caret or a backtrace that differs between engines is a RULE 2
violation, not a cosmetic issue.

## Optimizations must generalize (the bar is a compiler, not an example)

The compile-time optimizations (const-fold, auto-const, auto-pure, inline,
specialize, DCE, short-circuit) exist to do for MyLang what a `-O3` compiler
does: **everything knowable at compile time should fold.** A recurring failure
mode here was an optimization that passed its one hand-written test but did
**not** generalize — it worked "pro forma." Several shipped silently broken
(auto-pure that didn't propagate through a call so a 2-deep pure chain didn't
fold; const-fold / inline / specialize that only saw the *current* REPL input so
a call to a prior-input function never folded; a const-false `if` with no `else`
that left a NULL statement and broke the *next* line; no short-circuit folding at
all, so a `const FLAG=false; if (FLAG && …)` guard was never eliminated). Each
was found by a user in minutes of REPL play, not by the suite. So, when you add
or touch ANY optimization, a passing example is the START of the test set, not
the proof. Before calling it done:

- **Test CROSS-INPUT, not just single-compilation.** `check()` (the whole `-rt`
  suite) joins all of a test's source lines into **one** compilation, so it
  *structurally cannot* catch a pass that only sees the current input — yet the
  REPL compiles each input separately and is where users actually hit this. An
  optimizer that doesn't bridge inputs (the `prior_pure` / `prior_scope`
  plumbing on `resolve_names`/`AutoConst`/`Inliner`) regresses there invisibly.
  Add a **`repl:`** test that defines a helper in one input and exercises the
  optimization from a LATER input (`:show` the result). This is the single
  highest-value rule: every cross-input gap above was invisible to single-
  compilation tests by construction.
- **Test COMPOSITION and TRANSITIVITY, not one shape.** A rewrite that removes
  or replaces a node must be tested *followed by another statement*, as the last
  statement, inside a function body, nested, and **chained** (`g`→`f`→`h`,
  partial-const, a side-effecting operand). The bugs live at the seams: a
  folded-away statement that returns NULL breaks the next one; auto-pure that
  doesn't cross a call breaks the chain; an expression-bodied function body that
  a fold pass skips never folds. One example proves nothing about the seam.
- **Use C++ `-O3` as an ORACLE** where the comparison is meaningful (const-prop,
  folding, inlining, specialization, DCE, short-circuit — not machine-level
  codegen). Write the equivalent C++, `g++ -O3 -S`, and confirm MyLang folds
  what the compiler folds — or document *precisely* why not. The legitimate
  "why not"s are dynamic-typing soundness (`x+0`≠`x` since `x` may be a string;
  `false||5`≠`5` since `||` yields bool) and deliberately-out-of-scope passes
  (general algebraic simplification, loop unrolling, recursion folding). "It
  folds my example" is not the bar; "it folds what a compiler folds, or there's
  a written reason it can't" is.
- **State the PROPERTY, then test the property.** "A pure call with const args
  folds to a literal" is a property — so test a chain, a partial-const, a
  cross-input, a nested, and a side-effecting-operand case. If only the example
  works, the feature is unfinished: either generalize it or pin the limitation
  with a test that documents the current (limited) behavior, so the gap is
  *visible* and intentional rather than a latent surprise.

## Execution strategy: strip compile-time overhead first, THEN a bytecode VM

> ## ⛔ THE ABSOLUTE, NON-NEGOTIABLE RULE — ZERO AST AT RUNTIME ⛔
>
> **AFTER COMPILATION IS DONE, A SCRIPT RUNS WITH *ZERO* AST NODES. NONE.**
>
> This is the WHOLE POINT of the bytecode VM. Read it ten times:
>
> 1. **After codegen, there is NO `Construct*` reachable from the runtime
>    image.** Not in `Instr`, not in a pool, not in a side table, not behind an
>    index, not behind a `node_idx`, not in a `node_table`, not ANYWHERE.
> 2. **Every `Construct*` object is FREED after compilation.** The whole AST is
>    droppable. If a chunk pins even one `Construct*`, the goal is NOT met.
> 3. **A native op must NEVER call `node->eval(...)` at runtime — and none
>    CAN: the fallback ops are ALL DELETED** (`EvalStmt`, `EvalToSlot`,
>    `JumpIfFalse` — the opcodes no longer exist). The codegen is NO-FAIL: a
>    statement none of the compilers accept THROWS `NotLoweredEx` at compile
>    time (`throw_not_lowered`, always-on, release included) — a compiled
>    chunk structurally cannot re-enter the AST, and a future lowering gap
>    is a loud compile refusal, never a silent tree-walk.
> 4. **All information an op needs at runtime is extracted into POOLED,
>    SERIALIZABLE, AST-FREE data DURING compilation** — source `Loc`s in the loc
>    side table, member keys / catch types / literals / struct defs / arg carets
>    in their pools, etc. Pooled data is plain values (ints, strings, `Loc`s,
>    interned `UniqueId*`), NEVER a `Construct*`.
> 5. **A "loc-keyed" or "pc-keyed" table of `Construct*` is STILL A VIOLATION.**
>    (The former `Chunk::node_table` and the `ast_nodes` pool are DELETED —
>    `Chunk` holds NO `Construct*`-typed member AT ALL (`closure_defs` holds
>    `FuncDescriptor*`); `verify_ast_free` asserts every `Instr`'s
>    codegen-transient `node_idx` was nulled when codegen finishes.)
> 6. **During compilation you MAY hold `Construct*`** — e.g. an
>    `unordered_map<const Instr*, const Construct*>` (or the current `node_idx`
>    handle) to associate an op with its node before its final pc is known. That
>    is fine, and often simpler than indices. **But it is a COMPILE-TIME-ONLY
>    scratch structure; it is destroyed when codegen finishes.** The finished
>    chunk carries none of it.
> 7. **The ONLY exceptions are the REPL and the `-rt` test harness** (they
>    retain the AST for their own reasons — decompilation, differential
>    testing). A plain script run (`mylang file.my`, `-vm`, `.myv`) has ZERO
>    AST at runtime.
> 8. **This is what makes the `.myv` file possible** (`mylang -c file.my` →
>    binary, run with no AST — SHIPPED, see the format section). It would be
>    IMPOSSIBLE while any `Construct*` survived codegen. So this rule is not
>    aspirational polish — it is the load-bearing invariant the whole VM
>    exists to satisfy.
> 9. **When you find a construct that isn't natively lowered, NATIVIZE IT.** Do
>    not add a node-holding op. Do not relocate the node. Extract its loc/data
>    to a pool and emit real bytecode. (Since the no-fail contract landed, an
>    unlowered construct is a NotLoweredEx compile abort, so a gap cannot hide
>    — fix it by lowering, never by re-adding a fallback.)
> 10. **Say it once more: after compilation, NO AST NODES, NO `Construct*`, NO
>     pointers, NO indexes, NO tables — the AST is FREED and the script runs on
>     bytecode + pooled data alone.**
>
> **THE `.myv` STORED-BYTECODE FORMAT (`serialize.{h,cpp}`; the byte-level
SPEC is docs/myv-format.txt — read it before touching the format; design +
phases in plans/archived/myv-serializer.md) — THE ENDGAME ARTIFACT.**
`mylang -c file.my [-o out.myv] [--strip-source]` runs the full pipeline
(run-side flags: `--source ROOT`, `-f`/`--force` - see the SOURCE
REFERENCE below)
(parse → infer → optimize → `vm_compile(root, jit=false)`) and writes the
VM image; `mylang file.myv` runs it with NO lexer, NO parser, NO optimizer
— the file argument is detected by CONTENT (`myv_is_image`, the "MYLV"
magic), never by extension. `-vd file.myv` disassembles a LOADED image via
**`disassemble_image`** (disasm.cpp), the loaded twin of
`disassemble_program` — the ROUND-TRIP ORACLE.
**ONLY the VM image is stored, never native code:** the JIT rewrites code
IN PLACE (inserting `EnterNative`, deleting originals) against fragments
that cannot be relocated, so `-c` compiles with `jit=false` (the new
`vm_compile(root, jit)` / `vm_precompile_all(root, jit)` parameter) and the
LOADER re-runs the tier — **`vm_jit_loaded_image`** (vm.cpp) mirrors
`vm_precompile_all`'s TWO PASSES: recompute every chunk's `native_leaf`
(derived from the ops - `jit_chunk_is_native_leaf`, so it is never stored),
then jit each body with a `JitCtx` REBUILT from the image (global slot →
descriptor resolved BY NAME through `global_func_names`, plus the newly
serialized `VmProgram::global_slot_reassigned`), then main. That is what
makes a loaded image's `-vd` byte-identical to a fresh compile's.
**The format** (all little-endian, fixed records, NO compression - the
no-deps rule): magic + `MYV_FORMAT_VERSION` (exact match) + an endian mark
+ a **BUILTIN-SET FINGERPRINT** + the **SOURCE REFERENCE** + the string
table, then a TABLE OF CONTENTS (v20: the struct and descriptor counts),
structs, descriptors, chunks (root first), globals. **The loader reads in
three phases - IDENTITY (a shell per struct and descriptor, from the
counts), CONTENT (the records, in file order), WIRING (layouts, deferred
checks) - so a cross-table index resolves wherever it appears (#52: a
struct's const member naming a function). Nothing may read a SHELL's
fields during CONTENT**: the `func` value case defers its capture-free
check to WIRING, since a shell's empty capture list would pass it
vacuously (plans/myv-table-ordering.md).
Cross-references
are INDICES or NAMES, never pointers: a `UniqueId*` is a string index (the
loader re-interns), a `Builtin` is its NAME (`vm_lookup_builtin` re-resolves;
an unknown name is refused), struct defs / descriptors are table indices.
Values go through a recursive codec (none/bool/int/float/str/array WITH its
storage kind + readonly/dict + default/struct instance/struct descriptor/
FuncObject/class instance/builtin, the last by NAME since v39) that ABORTS
on an unlisted type - an image is never silently lossy. **A struct
reference may name one of the BINARY's reflection structs (StructField /
StructLayout / Type) by a reserved number (v40)**, as a struct value's def
or a member key's bake: a folded `type(x)` is a constant Type instance,
which no program's struct table holds, so `-c` refused every program that
asked one, and a member read on a reflection value (`layout(S).fields`)
lost its bake without a word (found 2026-11-11 by
`driver_checks`' round trip, which covers tests/int too since). Struct
LAYOUT is recomputed at load (`compute_layout`), never stored.
**THE COMPACT INSTRUCTION ENCODING (v3, 2026-07-29).** The fixed 27-byte
field-wise record was 37% of an image; an instruction is now
`op:u8 flags:u16 [the present fields]`, where the flags word gives a
per-field WIDTH CODE - `pa`/`pb` 3 bits each (0 = at its default and NOT
stored, else 1/2/4/8 bytes), `target`/`target2` 2 bits each (0/1/2/4
bytes), one bit each for `aop` and `opflags`, and bits 12-15 RESERVED
(the reader REFUSES a nonzero, so a later version can spend them without
a v3 reader misreading the file). Chosen from a CENSUS over bench/ +
samples/ (3483 instructions): `target` present 95% / one byte in 97% of
those, `target2` default 48%, `pa` default 32% + one byte 66%, `pb`
default 54% - so the dominant instruction is 5-6 bytes, not 27. Two
notes: (1) it is SELF-DESCRIBING on purpose - a per-opcode "which fields
does this op use" table would save the flags word, but this codebase has
a history of per-opcode tables going stale when an op is added
(`visit_use_def`, `op_writes_scalar`, `visit_pc_fields`) and here a stale
entry would mean SILENT DATA LOSS in a stored image; (2) `pa == -1` is
both "unset slot" and the literal -1, which is NOT ambiguous on disk -
the field is not stored and the reader's default restores exactly -1,
while `opflags` separately says whether the operand is a literal (pinned
by the round-trip test's edge-value program: a `-1` literal, every int
width, 8-byte float payloads). Still NOT in-format compression (no
dictionary, no entropy coding, no cross-field bit packing; every field is
a plain little-endian integer at a byte boundary, O(1) decode, two
compiles byte-identical) - the no-compression decision record stands.
Measured: shopping's code section 4741 -> 1086 bytes, the image
10243 -> 6588 (-36%); gcd is now 1.14x its source, shopping 2.44x.
**DERIVED POOLS ARE NOT STORED (v4, same day).** `boxed_ops` is a pure
function of the final code + the loc side table, so the image holds none
of its 49-byte entries: `read_chunk` calls **`build_boxed_ops`** - now
exported from codegen.h for exactly this - once a chunk is read (LAST,
since it needs `locs`), the same rebuild-a-derived-twin shape
`catch_uids` already used. The point is SINGLE SOURCE OF TRUTH as much as
bytes: the loader runs the function CODEGEN runs, so the pool the JIT
bakes `&boxed_ops[target2]` against cannot drift from what a compile
produced. `target2` (the pool index) is still stored and simply
overwritten with the identical value. The `Operand` read/write codec fell
out of serialize.cpp with it - the derived pool was its only user, which
`-Werror=unused-function` pointed out. **The obvious oracle is
INSUFFICIENT and the test says so:** `-vd` prints only each entry's
`target` + `aop`, so byte-identical dumps do NOT cover the rebuilt
operands or carets - the round-trip test compares the pools
FIELD-FOR-FIELD (both Operands' live union member per `lit_kind`, both
Locs) over the root and every function chunk, and COUNTS them so an edit
to its program cannot make the check vacuously pass on two empty pools;
separately, a `dyn` div0 in a JIT'd loop (whose caret the JIT stamps
straight from `boxed_ops[i].start/end`) renders byte-identically from an
image and from source. Measured: shopping 6588 -> 5641, gcd 1957 = 1.08x
its source; cumulative from v1 shopping -56%, gcd -60%.
**⛔ AND `ref_slots` IS DERIVED TOO (v18, 2026-09-22) - THE ONE POOL WHOSE
STORED COPY WAS DANGEROUS, NOT MERELY REDUNDANT.** It decides what a frame
pop RELEASES, what the return arms scan, what the frameless gate counts.
`myv_fuzz` flipped ONE bit of the stored list (`[1, 2]` -> `[0, 2]`,
small-1305): the temp two closures were built in went unlisted, the
release scan skipped it, and the image ran to the right answer while
LeakSanitizer reported both at exit - the failure mode the format text
used to call "accepted" for a wrong list. It is not accepted; it is gone:
`myv_read` calls `compute_ref_slots` (codegen.h) right after
`compute_nonneg_slots`, with the descriptor's seeds from `ref_seeds_of` -
the SAME function `compile_func_body` uses, so the two seed sets cannot
drift - and the record left the format. The placement rule is
nonneg_slots': after `vm_verify_program` (the walk reads operands),
before the JIT (which bakes the list into its release arms).
`myv_round_trip` compares the derived lists entry-for-entry on every
chunk and counts them; `myv_ref_slots_derived` tampers the writer-side
lists and requires the loaded ones to be the pristine derivation
(watched: with the rebuild removed, or its seeds dropped, both it and the
round trip fail - the JIT's release arms differ). **A pool that a
mutation can turn into a wrong LIFETIME decision is not a bytes question;
derive it.**
**⛔ AND A PRIMARY FACT STORED TWICE MUST BE CHECKED, NOT MADE ONE (v19,
2026-09-22 - learned in two steps the same day).** `root_slot_count` is
the root chunk's `slot_count` written a second time in the globals
section, and the two had different consumers: the loader pushed main's
WINDOW from the second record while the JIT baked main's frame size into
its return arm from the chunk's (`ck.slot_count + ck.n_temps`, #97 step
2b). One byte in the chunk's copy (myv_fuzz fat-316, 26 -> 145) made the
exception path release a frame of a different size than the one pushed;
LeakSanitizer reported the escaped reference after the uncaught throw.
The FIRST fix dropped the second record - "derive it from the chunk" -
and the very next fuzz run answered with fat-311: the chunk's copy
mutated 22 -> 101, now undetectable, and the register cache took the
TEMPS for locals (the count is what partitions the frame), pinned one
that also held a reference at another pc, and leaked it. `slot_count`
is PRIMARY data with no derivation, unlike `ref_slots` above: for such a
fact a redundant copy is not waste, it is the only way a mutation can be
SEEN. So both copies are written and `vm_verify_program` refuses an
image whose two disagree - the rule the function chunks already had
(`slot_count == frame_size`). **Derive what has a derivation; duplicate
and CHECK what does not.** Pinned by `myv_root_slot_count_checked` (both
copies tampered, each a refusal by name; watched: both accepted with the
check out).
**THE DELTA-CODED LOC TABLE (v5, same day).** `{u32 pc, u32 line, u32
col, u32 line, u32 col}` = 20 bytes per entry, ~19 of them zero (over
bench/ + samples/, 969 entries: the pc delta never exceeded 19, the
widest caret column was 99), became FOUR bytes - `pcd` u8 (pc - prev_pc),
`lined` i8 (start.line - prev_line), `col` u8, `ecol` u8 (end.col,
IMPLYING end.line == start.line). NO odd widths: a field is EITHER one
byte OR a reserved sentinel byte (255, or -128 for the signed one)
followed by a plain 4-byte little-endian int32 - `put_u8_esc` /
`put_i8_esc`. **Nothing in this format is a 5-byte (or any
non-multiple-of-8-bit) integer needing a shifted top byte** - the
maintainer's explicit constraint, which also rules out LEB128/varints
(byte-granular but bit-TAGGED, the same variable-length machinery the
16-byte-instruction experiment rejected). Folding the end LINE into
`ecol`'s escape is what got 4 bytes rather than 5: 97.7% of entries end
on the line they start, so a dedicated end-line byte would serve 22
entries of 969; a multi-line span costs 4+8 and the (unreachable)
all-four-escaped worst case 24. ON-DISK ONLY - the loader rebuilds the
same `vector<LocEntry>`, so `loc_at`'s binary search is untouched.
**The `-vd` oracle is again INSUFFICIENT** (the dump prints
`pc -> start.line:col`, NEVER `end` - half of every caret), so
`myv_locs_equal` compares tables ENTRY-FOR-ENTRY naming the first
mismatch, and the new `myv_loc_escapes` test forces BOTH escapes (a
statement indented 320 columns; a 200-line gap between two throwing ops),
ASSERTS they were taken so it cannot pass vacuously, and compares. It
caught a real trap on its first run: **`myv_read` runs the load-time JIT,
which inserts EnterNative and REMAPS every pc including the loc table's**
- so any test comparing a written image against an in-memory program must
write FIRST, then `vm_jit_loaded_image` the in-memory side (what
`myv_round_trip` already did). Measured: the loc section 796 -> 212,
the image 5641 -> 5057; **gcd 1765 = 0.98x its source, an image SMALLER
than the .my**; cumulative from v1 shopping -61%, gcd -64%.
**NARROW POOL LOCS (v6, same day).** Every caret pool writes its Locs
through ONE function, so narrowing `Writer::locv`/`Reader::locv` from two
`u32`s (8 bytes) to **`u16` line + `u8` col (3 bytes)** - same whole-byte
sentinel escapes to a plain 4-byte int32 - shrank `member_keys`,
`builtin_calls`, `call_sites`, `emplace_sites`, `incdec_sites`,
`incdec_chains`, `chain_locs`, `throws`, `boxed_ctors` and
`inline_frames` at once. `u16` for the line, NOT a byte, because these
Locs are ABSOLUTE: unlike the loc TABLE's they have no ordering
relationship to delta against, and a one-byte line would escape in any
file over 254 lines. Measured over bench/ + samples/: 1618 pool Locs,
widest line 206, widest column 77, so nothing escapes in practice
(12944 -> 4854 bytes corpus-wide). The escape test now covers ALL FOUR
Loc escapes in one program - the table's (col > 254, line delta > 127)
and a pool's (col > 254, line > 65534) - via a 320-column indent plus
65600 filler lines before an indented `append(arr, s.v + 1)` whose carets
land in builtin_calls/member_keys; it ASSERTS each of the four fired and
compares tables AND pools entry-for-entry (`myv_pool_locs_equal`). A
65605-line source compiles in 9ms, so `-rt` stays at 0.7s. Measured:
shopping 5057 -> 4327 = **1.60x** its source, **gcd 1580 = 0.87x**;
cumulative from v1 shopping **-66%**, gcd **-68%**.
**THE BUILTIN-SLOT HAZARD (found + fixed here):** `SymbolsType` is a
`std::map<const UniqueId *, ...>` keyed by the interned POINTER, so the
builtin table's slot order differed PER PROCESS - a baked
`SymKind::builtin` slot would resolve to a DIFFERENT builtin after a load.
`build_builtin_table_once` now sorts by NAME (deterministic given the
builtin SET), and the image carries `builtin_set_fingerprint()` (count + a
name hash) so a binary with a different set is refused instead of silently
calling the wrong builtin. `-c` also registers `argv` before compiling, so
the compile sees exactly the run's builtin set.
**THE SOURCE REFERENCE (v2, 2026-07-29) - the image does NOT embed the
program text.** v1 embedded the whole source so an error could quote the
offending line; that made the text the second-largest section of an image
(21% of samples/shopping) and meant a `.myv` could never be smaller than
its `.my`. It now stores a `MyvSourceRef` (serialize.h): `root` (the
project root) + `rel` (the source path relative to it) + `abs` (the
compile-time absolute path) + a **CRC32** and byte SIZE of the file -
~100 bytes instead of the program. `myv_source_ref(path)` builds it at
`-c` time; the ROOT is the compile-time CWD when the source lives under
it, else the source's OWN directory, so `rel` is ALWAYS non-empty and an
image is RELOCATABLE (a `rel` full of `..` hops would not be).
`resolve_source` (serialize.cpp) then decides at LOAD time: `--source
ROOT` given -> look ONLY under it (an explicit root that lacks the file
is a mistake worth reporting, not a reason to fall back to a stale
absolute path); else the stored `abs`, then `root/rel`. A file that is
THERE but whose size/CRC32 differs is REFUSED with a warning (a caret
drawn on the wrong text is worse than no caret) unless `-f`/`--force`,
which uses it and warns that carets may be misplaced. An ABSENT file is
SILENT - shipping an image alone is ordinary. `MyvSource` carries
`{lines, name, warning}`; the driver prints the warning to stderr and
passes `name` into `format_exception`, which now takes an optional
`src_name` and renders " at FILE, line L, col C" (a plain SCRIPT run
passes its path too, so the two forms agree; `-e`/the REPL pass "" and
are unchanged). CRC32 is the textbook reflected form computed a bit at a
time in `crc32_of` (no table to carry; it runs twice per file lifetime).
`--strip-source` now stores NO reference at all - so such an image also
leaks no local paths. Path math is hand-rolled (`is_absolute`/`cwd_path`/
`join_path`, `getcwd` behind an `#ifdef _WIN32`): `<filesystem>` would
need `-lstdc++fs` on the older GCCs CI still builds with.
Errors from an image are byte-identical to the source run when the
reference resolves (pinned by a byte-compare); with no usable source the
located header + backtrace still name file/line/func, `errfmt`'s
no-source mode. Compiling twice is byte-identical (pinned). A
corrupt/truncated/incompatible file is a clean `MyvError`.
**THE LOADER IS HOSTILE-INPUT HARDENED (#137), in THREE layers, and the
layering is the point** - each bounds a different KIND of field, and the
first two cannot see what the third checks:
(1) **`Reader::countv`** - an element count, by the bytes REMAINING
    (and **`Reader::uid_req`** beside it: a NAME its record cannot do
    without - a struct's, a field's, a parameter's - refused in its null
    form, 0xFFFFFFFF; myv_fuzz fat-259/fat-309, 2026-10-04: a nameless
    struct loaded cleanly and crashed the `throw` that rendered it. The
    names that may be null, and the forms that need the rest, are listed
    in docs/myv-format.txt under `uid`);
(2) **`Reader::sizev`** - a STANDALONE count that no record array follows
    (a chunk's `slot_count`/`n_temps`, its dict/dyn iterator and try-region
    slices, a descriptor's `frame_size`), by the WHOLE FILE. These had no
    bound at all, and the failure was a HANG, not a crash: one mutated top
    byte made `n_dyn_iters` 234 million and the run sat there building the
    slice, with a BYTE-IDENTICAL disassembly either way;
(3) **`vm_verify_program` -> `verify_chunk`** - every INSTRUCTION OPERAND,
    against the table it indexes. This is the layer the byte-level ones
    structurally cannot do: the format stores instructions field-wise, so
    the reader cannot know which field is a pool index, a frame slot or a
    pc. Run BEFORE the load-time JIT, which bakes pool ENTRY ADDRESSES into
    machine code. It also bounds the pc-KEYED side tables - `locs`,
    `base_locs`, `inline_ctxs` - which look harmless (they are only ever
    binary-searched for an exact match) but are REMAPPED by indexing
    (`l.pc = remap[l.pc]`), and a closure's CAPTURE descriptors, which
    `read_sym` turns into frame/global/capture/builtin slot reads. Plus the
    STATIC CROSS-FIELD facts: a boxed op's `aop` must be one `vm_num_binop`
    can dispatch (asked of the dispatch's OWN tables via
    `vm_aop_dispatchable`, so the two cannot drift); a def a byte-level path
    writes through must be POD; a ctor's arg count must FIT its def (`<=`,
    not `==` - a trailing `opt` field is skippable at the call site, which
    the suite caught the moment `==` was tried); and a baked ctor plan's
    per-field byte offset plus ITS OWN store width must land inside the
    instance (the width matters: a blanket 8 falsely refuses a trailing
    bool). **And ONE PATH property (2026-09-21): the HANDLER-STACK
    BALANCE** (`handler_balance_fault`, codegen.h) - `PopHandler` is a
    bare `pop_back()` on a stack every frame of the activation shares,
    so a chunk that can reach one with nothing of its own pushed pops
    the caller's handler, or an empty vector (myv_fuzz: ONE opcode byte,
    a SEGV in the assert-free build). No operand bound sees it; a
    forward dataflow of the depth over the CFG does (+1/-1 through
    push/pop, joins must agree, a region's exceptional entries seeded at
    its push depth). It runs on stored images and, ASSERTS-only, on
    every chunk codegen emits, so the rule and the compiler cannot
    drift apart. **⛔ AND A BOUND THAT ONLY LOOKS COMPLETE (same day):
    `a_reg`/`b_reg` skip the frame-slot bound when the operand's lit
    flag is set - right for an op that READS the flag (StoreElemInt,
    `read_int_operand`), a hole for one that reads `a_slot()` /
    `b_slot()` unconditionally (DictStore, StoreElemValue, StoreMemberV,
    StoreElem2V: codegen materialises their literals into temps, so a
    set flag never comes from a compile). One mutated `opflags` bit
    and the handler indexed the frame with the payload. Those rows use
    `a_slot_only`/`b_slot_only`, which REFUSE the flag; and a
    `chain_locs` entry a two-level op dereferences as a PAIR
    (`chain_pair`: StoreElem2V, whose index was not bounded at all, and
    the LoadElem2 reads) must hold two. **When you bound an operand,
    read the HANDLER, not the encoding: what the VM does with the field
    is the contract, and the encoding can say "literal" about a field
    the VM never asks.** **AND THE CONVERSE (2026-09-22): AN OPERAND NO
    HANDLER READS IS STILL AN OPERAND.** A planned StructCtorV's `a`
    dual is its computed-argument MINI-RUN, consumed by NO handler and
    by exactly one analysis - `visit_use_def`'s `run(base, cnt)`, which
    ITERATES the count. Nothing bounded it, so nothing could trip at
    run time, and the failure was a HANG at load: a burst mutation made
    the count 0x73A07676 and the load-time liveness walked two billion
    uses per op (myv_fuzz small-938). The verifier runs the same
    `run()` bound on it now, and a `-1` base must carry a zero count.
    **Bound what the ANALYSES read, not only what the VM reads.**
**⛔ AND A FOURTH SHAPE ALL THREE LAYERS MISS BY CONSTRUCTION: A
CONSTRUCTOR THE LOADER ITSELF CALLS (2026-08-25).** The three layers
bound what an image CONTAINS. They cannot bound an argument the READER
supplies: `read_value`'s `func` case built
`FuncObject(desc, nullptr)`, whose ctor ran `get_root_ctx(nullptr)` -
`while (ctx->parent)` on a null pointer - so `mylang prog.myv`
SEGFAULTED for any image whose pool holds a FUNCTION value, i.e. on a
VALID image of our own making, not a hostile one. **A `pure func` in a
const array (`const OPS = [sq];`) is the whole reproducer**, and no net
saw it for one reason worth generalising: **no corpus program produced
that record**, so `myv_fuzz` mutated an image that never contained a
`func` value and `myv_round_trip` round-tripped one too. The fat fuzz
corpus now ends with exactly that shape, and `driver_checks` runs the
image and compares it to the source run (watched failing: `img 139`).
A ctx-less closure is capture-free - the reader now REFUSES any other
kind rather than trusting the writer's assertion - and gets a null
`capture_root`, for which `do_func_call` substitutes the CALLER's root.
**When a loader hands a value to a runtime constructor, the constructor's
PRECONDITIONS are part of the format's trust model.**
**⛔ AND A FIFTH, ON A VALID IMAGE AGAIN, AND ONLY THROUGH THE SCRIPT
DRIVER (2026-09-22): THE LOADED PROGRAM MOVES AFTER THE JIT RAN.** A
JIT'd root chunk is ADDRESS-BAKED - every NorecSite's `caller` (which the
record-less tier's retarget writes into a record's `ret_chunk`) and the
fragment -> chunk map name main's `Chunk` object - and `main()` moves the
VmProgram out of `myv_read`'s return slot into the variable it keeps
outside the `try` (`prog = myv_read(...)`; it must outlive the catch
handlers). The compile path called `jit_norec_rebind` after its identical
move; the load path did not, so `mylang prog.myv` resumed main at a
stack address that had gone out of scope on ANY image whose main takes a
SWITCHED call (recursion past the sync depth cap, an exception across a
call: 12_deep_switch, 07_exceptions, 23_baked_callee - ASan, or a wild
read in a release build that happened to print the right answer). Three
nets could not see it: `-rt` runs in-process and initialises its
`VmProgram loaded = myv_read(...)` (guaranteed elision, no move);
`myv_fuzz` runs the driver but its corpus has no switched call from
main; `driver_checks` had no deep image. **The rebind is the MOVE's job
now** - `VmProgram`'s move constructor and move assignment call
`jit_norec_rebind(root)` (vm.h states the contract), the harness's
explicit rebind loop is gone, and a caller cannot forget what the type
does for it. Pinned in-process by `vm_program_move_rebinds` (a
move-constructed and a move-assigned program's sites must name the
object it lives in; watched: the assignment's rebind alone removed
fails it, both removed kills the whole suite in the harness) and
end-to-end by the `driver_checks` deep-image case (watched failing).
**And the net that found it is now a rule: run EVERY corpus image
against its source run after a loader change** (`tests/functional/*` +
`samples/*`, stdout+rc compared; skip the two stdin-driven samples and
`rand_sort`) - `myv_round_trip` compares DUMPS, and a dump cannot see a
stale pointer.**
**TIER 2 - THE PROVENANCE GATE (`ML_UNTRUSTED_CHECK`, defs.h).** A few facts
no load-time pass can decide, because they belong to the VALUE in a slot and
not to the image: a flat array's storage-kind union tag, a struct field index
against the def the instance actually holds. Those sites check at RUN time,
gated on `g_untrusted_bytecode` - set by `myv_read`, FALSE for bytecode this
process compiled. **NOT tied to `ASSERTS`**, deliberately: the build that most
needs the check is an optimized, assert-free release running a shipped image,
which is exactly the one an assert-gated check abandons. `UNTRUSTED_CHECKS=0`
is the A/B lever, not a shipping config. Measured (`OPT=1 ASSERTS=0` both
sides, interleaved `--baseline`): suite geomean **1.006x**, the affected
struct/array benches scattered 0.95-1.05x with no consistent penalty - but
callgrind says the branch is REALLY there, **+9.4% Ir on 65_struct_field_sum**
and +2.2% on 58_structs, flat elsewhere. The instruction-vs-time divergence
again: a perfectly-predicted branch on a hot-cached global retires free beside
the real work (the same finding as the guard-elision family). Judge it on the
wall clock, and remember which number is which.

**⛔ A `noexcept` JIT HELPER MUST NOT THROW - AND SEVERAL DID (#142).** The
emitter gives a `void`-returning helper NO status test (that is what makes it
cheap), so an exception leaving one is `std::terminate`: the process dies with
no message, no caret, no backtrace. Four did - `jit_arr_len`,
`jit_load_elem_bool`, `jit_load_str_char`, `jit_member_fact_audit` - because
they read their base through `get_ref<T>()`, which THROWS on a type miss, and
because `read_int_slot` / `read_float_slot` / the planned ctor's arms ended in
a throwing `getval<T>()` behind an `ML_VM_CHECK` that a release compiles out.
Two of them also indexed a string or a flat array with a compile-PROVEN index
and no bound - a WILD READ, which is worse than a throw and is fatal in the
interpreter too.
**⛔ AND AN AUDIT OF OUR OWN CODEGEN IS A FALSE ALARM ON A DISK IMAGE.**
`jit_ret_audit` and `jit_member_fact_audit` assert things about what
CODEGEN emitted (that `ref_slots` lists every slot the emitted code can put
a reference in; that a proven slot holds the struct it was proven to hold).
On bytecode read off a disk that premise simply does not hold, so the
assertion is not a bug report - it aborts the process over an image the
loader deliberately accepted. Both now return early when
`g_untrusted_bytecode`. A wrong `ref_slots` does NOT only leak a reference,
though (it was believed to, until myv_fuzz small-390, 2026-10-06): the JIT
writes a slot OFF the list with two raw stores, so a returned reference
written there takes no retain, and the callee's frame frees it under the
caller - a double free. `ref_slots` is derived at load, and its one stored
input, a call's scalar-result bit, is honored only when the loader can
justify it (`myv_derive_ref_slots`, serialize.cpp; docs/myv-format.txt).
**The rule:** in a helper the emitter cannot get a status from, a type miss or
a bad index takes a DEFINED fallback (`none`, `0`), never a throw. The type
test costs nothing - `get_ref` performs it anyway; only the miss branch
changes. And **fix the INTERPRETED TWIN in the same change**: `ArrLen`,
`LoadStrChar` and `LoadElemBool` each have a hand-inlined copy in `vm.cpp`'s
dispatch with the identical hazard, and the unbounded index there is a wild
read even though the interpreter may legally throw.
**⛔ A FIFTH, FOUND BY THE FUZZER A MONTH LATER (fat-676, 2026-09-22),
AND THE TIER ITSELF WAS THE THROWER.** `jit_load_struct_elem` (the
whole-`p` foreach bind) was `void noexcept` on the argument that its base
is an inference-proven flat struct array. On an image the base is
whatever the mutated operand names, and `flat_structs()`'s
ML_UNTRUSTED_CHECK - the provenance tier, doing exactly its job - threw
the InternalErrorEx that then hit the `noexcept` boundary: `terminate
called after throwing an instance of 'InternalErrorEx'`, exit 134, on
an image the interpreted twin renders cleanly. So the two halves of
#142 must be applied TOGETHER: a helper reached from emitted code with
no status either takes a defined fallback OR becomes a STATUS helper
(`extern "C" int`, `catch (RuntimeException &)` ->
`g_vm_jit_exc.reset(e.clone())`, the emitter's `test eax` after the
call) - and a status helper is a CONVEYING op, so it leaves
`op_never_exits` (the NATIVE_LEAF bar: a leaf's direct caller ignores
the callee's status) for `op_fully_native`'s convey family, beside
LoadElemValue. `myv_struct_elem_base` requires the emitted helper to
have RUN (`g_jit_op_run`) and the right exception out of `vm_run`;
watched: the void shape terminates the whole suite. Reach note: no
corpus program emitted `load.selem` at all until
`tests/functional/27_struct_whole_p.my` (a whole-`p` bind needs a VALUE
use of `p`; every corpus foreach read fields only), so the leaf-bar
move costs nothing measurable.
**⛔ AND A TRIPWIRE ON A CODEGEN-PROVEN ARM IS A FALSE ALARM ON AN
IMAGE, LIKE THE AUDITS ABOVE (fat-845 / fat-260, same day).**
`read_float_slot`'s "a `th==f` operand holds a float" and
`vm_unpack_elem_body`'s "the base is an array" are `ML_VM_CHECK`s that
state an interpreter INVARIANT for bytecode we compiled - and on an
image the proof is input, so they aborted the debug lane where the
assert-free build gave the defined answer (0.0; TypeErrorEx). The
spelling for that case is the `ml_untrusted_bytecode()` idiom (defs.h):
`ML_VM_CHECK(ml_untrusted_bytecode() || <invariant>)`, the tripwire
kept for our own bytecode and silent for a loaded image, so the
outcome is the SAME in every build (`myv_untrusted_proven_arms`,
watched aborting both ways). When a fuzz finding is a DEBUG-ONLY abort
on an image, ask which side of that line the assertion is on before
calling it harmless.
**⛔ AND A SIXTH (2026-10-21, myv_fuzz seed 249888766): A HELPER HANDED A
SLOT INDEX READS THE FRAME, AND THE EMITTER MAY KEEP THAT SLOT IN A
REGISTER.** ForStepElemInt's gate-decline tier, `jit_for_step_elem`,
took the loop counter's slot number and stepped `ctx->frame->at(i)` -
but `pick_visit_op` lets the op keep the counter pinned, so the slot
held whatever was there before the loop (a `none`, in a slot nothing had
written) and `getval<int_type>` threw through `noexcept`. Not an image
bug: `for (...) { var e = a[i]; ... }` over a slice aborted the default
engine. A slow tier gets a pinned value AS A VALUE, read through the
cache-aware `read_slot` before the call (as `jit_elem_int_value` gets
the stepped counter), or the op flushes first. Before handing a helper
a slot index, ask whether `pick_visit_op` lets that slot live in a
register at this pc.
**⛔ AND A SEVENTH (#82, 2026-11-23, myv_fuzz fat-286): A PIN IS WRITTEN
BACK RAW, SO AN IMAGE KEEPS NO REF-LISTED SLOT IN A REGISTER.** A pinned
value's write-back is a scalar tag and a payload (`flush_cache`), never a
release - sound only while inference proves the slot holds that scalar,
which an image's bytecode does not prove. One mutated byte stored a
dict loop's string key into a float accumulator pinned from a later
definition, and the write-back leaked the string. While
`vm_jit_loaded_image` runs (`g_jit_image_pass`, vm.h) `jit_pin_refused`
keeps every ref-listed slot in memory (the scan's admission, the pick's
outputs); compiled programs - 64 of 369 corpus programs pin such a slot
- are untouched. **A new way to keep a slot in a register must ask
`jit_pin_refused`.** A SPILL HOME counts (fat-170, 2026-11-27): it is
written back raw too, and the scan's own home tier (`lsra_homes`) was
missed, so a builtin's string written into a homed loop counter leaked.
The homes are filtered where they are consumed (`spill_hot`), whatever
produced them. Record: docs/jit-optimizations.md, *#82*.
**⛔ AND AN EIGHTH (#88, 2026-11-24, myv_fuzz fat-115): A BOUNDS TEST
ON A SIGNED INDEX COMPARES ALL 64 BITS.** `static_cast<size_type>(idx)
>= arr.size()` truncates to 32 bits, so a huge index whose low half is
small passes - and the JIT hands a struct-foreach field read its index
as the slot's RAW payload, so an image whose index operand names a
float slot passed 2.5's bits (low half zero) for 0, and the read went
`idx * stride` past the buffer. Compare `static_cast<uint64_t>(idx)`
(or `size_t`, 64 bits on every platform we build); and bound a
product by the COUNT, never `idx * sizeof(T)`, which wraps.

Two producer-side rules fell out: **only PRE-JIT bytecode is storable**
(`myv_write` ML_CHECKs it - the JIT rewrites code in place and fragments
are not serialized, so a post-jit image names fragments that do not
exist), and `vm_jit_loaded_image` iterates **this program's** chunks, not
the process-global `g_func_chunks` (which nothing prunes, so it re-JIT'd
freed programs' chunks). Measured over 2000 mutations of two images: **0
crashes and 0 hangs in the LOAD**, from 19 hangs / 20 crashes. **AND THE
BUILD TYPE NO LONGER CHANGES THE ANSWER** - `OPT=1` and `OPT=1 ASSERTS=0`
now behave IDENTICALLY on the corrupt corpus, where before the assert-free
build turned named aborts into SIGSEGVs. That is the point of doing this
at LOAD: a check that runs once, in every build, beats one that a release
flag removes. What
remains, deliberately, is a structurally VALID image whose VALUES are
nonsense: it can still trip a runtime `ML_CHECK` (a named abort, never a
SIGSEGV) or loop forever - proving a slot's type at every pc would be a
bytecode type-checker, and halting is undecidable. `-rt`'s
`myv_corrupt_refused` is the net: it writes 0xFFFFFFFF over every
4-byte-aligned word and requires each load to be a clean Exception,
knowing nothing about which words are counts or indices. The BROAD net is
**`tests/myv_fuzz BINARY`** (stdlib-only, like `nested_fuzz`): five
mutation modes over a small and a fat image, a crash always failing the
run and `--triage` telling a non-terminating PROGRAM (legitimate - it
loads cleanly) from a hang in the LOADER (a bug). **Run it after any
format or loader change**, against BOTH a debug (ASan+UBSan) and an
`OPT=1 ASSERTS=0` build - they catch different things, and it found the
tier-2 throw-through-noexcept and the codegen-audit false alarm below
within minutes of being checked in. A finding is SAVED, because an image
embeds its SOURCE PATH (its seed replays it only through `tests/run`, on a
build of the same commit - tests/CLAUDE.md). Its sibling
**`tests/repl_fuzz BINARY`** does the same for the REPL - a THIRD front
end that shares almost none of the script path (its own incremental
inferencer with cross-input type commitment, retained per-input ASTs, an
open world of map-resident redefinable globals, and a dozen `:` commands
that parse arbitrary text). Its generator is TEMPLATE-based, not
byte-random: random bytes bounce off the lexer, while these reach the
passes that hold state ACROSS inputs. Run it under **RECYCLE=1 + ASan** -
the REPL retains ASTs, so it is where a stale-node identity bug would
live, and that is the detector CLAUDE.md already names for the class. Verified:
83/84 of bench/ + samples/ run identically from an image (the one
exception, rand_sort, calls `rand()`), and since dicts keep insertion
order (#50) a loaded image's dicts iterate exactly as the written ones
(the order a const dict printed in used to be the one difference between
a loaded image's `-vd` and a fresh compile's). Sizes vs the source (after v3's compact
instructions, v4's dropped derived pool, v5's delta locs, v6's narrow
pool Locs): fib 2.26x, shopping 1.60x, gcd 0.87x - SMALLER than its
source (v1 was 4.7x / 4.76x / 2.72x). The REPL is out of scope
(it retains ASTs).

**THE RULE IS NOW FULLY SATISFIED AND MACHINE-PROVEN** (2026-07-15,
> plans/archived/vm-ast-free-runtime.md): the call model runs on the serializable
> **`FuncDescriptor`** (funcdesc.h) — `FuncObject::func` points at it, never
> at a `FuncDeclStmt`; params bind from its `ParamDesc` snapshot, captures
> snapshot via its resolved kind/slot list (`read_sym`), backtraces and the
> reflection builtins read it, `Chunk::closure_defs` holds descriptors, and
> chunks are keyed/stamped on the descriptor. `vm_compile` MOVES every
> descriptor + `StructTypeDef` into the **`VmProgram`** image, and the script
> driver then calls **`vm_ast_teardown`** (ASSERTS builds, debug AND default
> release; a no-op under ASSERTS=0): every descriptor's compile-time `decl`
> back-pointer is NULLED, the whole AST is destroyed — each freed node
> `memset(0)`ed by the Construct class `operator delete` — and
> `Construct::live_nodes == 0` is ML_CHECKed. The VM then runs with the AST
> provably gone. The historical inventory lives in
> `plans/archived/vm-fallback-elimination.md`; the descriptor/teardown design in
> `plans/archived/vm-ast-free-runtime.md`.

MyLang's performance philosophy is a two-front strategy, in this deliberate
order — the same order a real C/C++ compiler works in:

1. **Do at compile time everything a compiler would.** The AST tree-walker
   runs *at parse time* (const-eval) and the optimizer stack (fold,
   auto-const/pure, inline, specialize, monomorphize, M8, flat arrays,
   recursion unroll, int-algebra) rewrites the tree into an **optimal AST**
   with the pointless work already removed. This is the project's defining
   trait and is **not** compromised for the VM: the tree-walker is a permanent
   part of the compiler — both as the parse-time const evaluator (woven into
   the parser; it can *never* be a VM's job, since const-eval happens before
   any bytecode exists) and as the producer of the optimized AST the VM
   consumes. A `-vm` run still runs every optimizer pass, then lowers the
   result; the VM never re-does compile-time work.
2. **THEN execute that optimal AST fast at runtime with a bytecode VM.** The
   tree-walker is already ~2.7x faster than CPython (geomean); a flat bytecode
   interpreter removes the residual per-node virtual-dispatch tax — which we
   *measured* to be the tree-walker's floor (an instruction-count study with
   cachegrind killed node-level "superinstructions": fusing a typed operator's
   operand reads saved ~1 instruction/iteration, 0.03%, because it only trades
   a well-predicted monomorphic vcall for an equal-length inline branch; the
   per-node dispatch can only be removed *wholesale*, which is what a VM does).
   The target was **5-10x CPython**; with the native tier it was crossed
   (10.25x on 2026-07-28, see the JIT sections).

The VM does **not** replace the runtime value/scope model — it reuses
`EvalValue`, `EvalContext`, `Frame`/slots, the global/builtin tables,
`num_bin_op`, the `Type` ops, and every builtin unchanged. It is a *dispatch
strategy* (a flat instruction stream + a switch loop) layered over the same
runtime, not a second interpreter — which is what keeps it small and correct.

**THE OP INVENTORY LIVES IN `docs/vm-ops.md`** - which source construct
becomes which opcode, what its operands mean, which pool carries its caret,
and which shapes deliberately decline to a slower tier; plus the side tables
and the `-vd` dump's contents. The authoritative opcode LIST is
`ML_FOR_EACH_OPCODE` in `src/bytecode.h`; that file explains what they are
for. **Read the entry for a construct before changing how it lowers.**

Two consequences of it are load-bearing everywhere, so they are stated here:
the codegen is **NO-FAIL** (every construct lowers or the compiler throws
`NotLoweredEx` — there is no fallback opcode and no path back to the AST, so
a gap is a loud compile refusal, never a silent tree-walk), and **a new op
that writes a frame slot must join `visit_use_def` AND be classified in
`op_writes_scalar`**, while one with a pc field must join
`visit_pc_fields` — those tables are audited, and their consumers run at
different pipeline stages (see THE AUDIT-TABLE STAGE TRAP).

**A NEW OPCODE MUST ALSO BE CLASSIFIED IN `verify_chunk`** (codegen.cpp,
#137) — the post-load structural verifier that bounds every operand against
the table it indexes. That switch has **no `default` case on purpose**, so
adding an opcode FAILS THE BUILD (`-Werror=switch`) until it is classified;
do not "fix" that error with a default. It is the same audit-table trap in
its worst form — a stale entry there is not a lost optimization but SILENT
acceptance of an unchecked operand from a hostile file. `vm_compile` runs
the verifier over its own output under ASSERTS, so a mis-classification
fails the whole suite rather than a `.myv` in the field; that net caught
three wrong entries the day it was written, and one real defect (the
bytecode splice emitting a `MoveV` into frame slot **-1** when the callee's
result is discarded).

The register choice (over a stack machine, which the already-M8-optimized
tree-walker would beat) is also the right IR for the native x86-64 tier.
Design record: `plans/archived/bytecode-vm.md`.

> **⛔ VERIFY NATIVE EMISSION AND EXECUTION WITH HARD EVIDENCE — DON'T ASSUME
> "IT WORKS" (maintainer, 2026-07-21). ⛔** When you nativize a VM op (add it to
> `jit_op_eligible` + an `emit_op` case) or emit ANY new machine code, you have
> NOT finished until you have PROVEN, with hard evidence, that (1) the native
> instructions you expect are actually EMITTED, and (2) they are actually
> EXECUTED at runtime. **Be pessimistic: assume it does NOT work until the
> evidence says otherwise beyond any doubt — VERY OFTEN it doesn't.** A passing
> differential (`-tw` == `-vm`) proves only the RESULT is right, which the
> INTERPRETER can produce — it does NOT prove your native code ran. The trap
> that motivated this rule: six ops were "nativized" and claimed to "shrink
> islands to 0", but a per-op runtime counter revealed FOUR of the six never
> executed in common loop shapes (an op isolated by a boxed neighbour is
> sub-`MIN_RUN` → no fragment → interpreted; the container gate's stale
> `op_is_simple_island` whitelist classifies `MoveV`/`LoadConstV` as ISLANDS, so
> their `jit_*` helpers are never called; and a `SubscriptV` container was
> byte-identical to a `MemberV` one that ran, yet `SubscriptV` executed 0 times —
> an unresolved discrepancy). The "island-op occurrences → 0" claim was the M1
> container-plan (ELIGIBILITY) view — hypothetical, since the model isn't
> flipped — NOT execution. **How to get the evidence, every time:** a PER-OP
> runtime coverage counter (`g_jit_op_run[op]`, bumped inside the helper) + a
> `jit:` TEST that runs a loop exercising the op and asserts BOTH the result AND
> that the counter bumped; `-vdj` to read the actual emitted machine code;
> `MYLANG_JITOPS`-style instrumentation to see per-op call counts on real
> benches. If the counter doesn't bump, the op is nativized-but-dead — a real
> gap, not a nitpick. This is the per-op form of the "prove the code ran" HARD
> RULE (see *Benchmarks*); apply it to EVERY native-codegen change.

**THE MODEL FLIP — native CONTAINERS with bytecode ISLANDS
(`plans/archived/model-flip.md`, M1-M4a landed; M4b measured MOOT — see
the end of this paragraph).** The endgame inversion of the JIT: flip
"BYTECODE with native ISLANDS" (a bytecode chunk, some runs replaced by
`EnterNative`, the interpreter driving between them) into "NATIVE with bytecode
ISLANDS" — EVERY function becomes ONE `call`-able native BLOB; its
un-nativizable regions become islands reached via `call vm_exec_block(from)`;
the native code DRIVES, the interpreter is called only per-island (block-level
dispatch, not per-op). This universalizes native `call <offset>` (not just leaf
callees) and is the platform for the N7 unboxing arc. **The flip is a MILESTONE
toward FULL-NATIVE AOT compilation, not primarily a short-term perf play**
(maintainer, 2026-07-21): every function becomes a `call`-able native blob whose
un-nativized regions are bytecode ISLANDS, and those islands become
progressively RARER as we teach the JIT to emit more ops natively — EXACTLY like
the AST→VM conversion removed its fallbacks (`EvalStmt`…) one op at a time until
the codegen was no-fail. `vm_exec_block` is the general escape hatch that lets us
ship the framework now and nativize ops incrementally; in the limit the islands
vanish and the program is 100% native. So judge the arc by "are islands
shrinking / is the call graph going native," not only by a single milestone's
benchmark delta (loop containers measured marginal — see M4b — yet the framework
is the point). Milestones **M1**
(container-plan analysis + `-vd`, no runtime change — LANDED) → **M2**
(`vm_exec_block` island executor — LANDED) → **M3** (whole-function container,
simplest mixed shape — LANDED) → M4 (island-exit dispatch + branches/loops) → M5
(native calls to EVERY function: the checked-return unwind + growable native
stack) → M6 (delete-originals / `.myv`-ready). **M2:** `vm_exec_block(ctx, act,
chunk, from_pc, *resume)` (vm.cpp) runs a single-entry interpreted ISLAND and
hands control back to the container — chosen model **(b)**: reuse `vm_dispatch`
unchanged (a `start_pc` param + a new `ExitBlock` terminator op that `return`s
with the resume pc), and FLIP the current frame's `boundary` bit for the run so
an island `ReturnV`/`Halt`/uncaught-throw hands back (set flow / signal) instead
of popping the frame — the container owns the real return; a caught island
exception continues. Returns `FellThrough`/`Returned`/`Raised`. **M3:**
`jit_try_container` (jit.cpp, tried first in `jit_compile_chunk`) compiles a
leaf STRAIGHT-LINE body that is exactly ONE contiguous island of simple boxed
scalar ops (`op_is_simple_island`) ending in `ReturnV` into a container — ONE
`EnterNative` at pc 0, the island as `call jit_exec_block(desc, island_pc)`
(`emit_island_call`: `test rax; jns` → FellThrough continues / RAISED exits so
`EnterNative` re-raises via the `g_vm_jit_exc` bridge), a native `ReturnV`, an
inserted `ExitBlock` + pc/side-table remap. A straight-line container is a
MECHANISM PROOF, not a win (the island runs interpreted either way — the win is
M4's native loop around an island), so it is gated OFF for small bodies
(`MIN_CONTAINER_ISLAND`). **M4a:** `jit_try_container` now admits NATIVE
BRANCHES (the loop control — `emit_branch` + `label[]`/`fixups`, whole body so
every target is fragment-local; a back edge may target the island START but not
an interior), so a native LOOP iterates in machine code around a straight-line
boxed island (only the island calls the interpreter). A loop container forms
regardless of island size (the win); a straight-line one keeps the MIN gate.
MEASURED −3.4% instructions on a synthetic loop (container vs `-nj`) — a real but
MODEST win, LIMITED by the per-island `vm_dispatch` RE-ENTRY overhead. Still one
island of simple boxed ops + no calls, so M1-M4a match NO bench/sample (real
loops have a multi-island init+body / richer ops) — ZERO suite impact; M4a is a
mechanism step + the M5 prerequisite. **M4b IS MOOT AS A PERF ITEM, MEASURED
(2026-07-28, plans/archived/model-flip.md "the prize is collected"):**
the nativize-ops
arc got there from the other side. 100% of bench + sample chunks are
container-READY, and `vm_dispatch`'s callgrind SELF cost is a CONSTANT 47
instructions (invocation entry + Halt) across every hot bench — the
interpreter loop does not execute in the steady state anywhere on the suite,
so there is no dispatch left for a flip to capture. The runtime already IS
"native driving, C++ helpers for the hard ops", reached by growing the islands
to cover everything rather than by flipping the driver. The one nonzero
residue is 70_exc_runtime_error's post-throw resume, an exception-PATH cost
(#74's territory, not a flip target). What remains of the flip is the
ARCHITECTURE milestone: M5-flip is largely subsumed by the M5b/c native sync
(docs/jit-optimizations.md)
calls, and M6 (delete-originals + `.myv`) has since landed. Proven
by the `jit_container` `-rt` test (`g_jit_container_calls` coverage + a
throw-from-island + a loop container) + differential + fuzzer + `-vdj`. Builds on
`plans/archived/native-call-impl.md` (v1 native calls) and
`plans/archived/native-aot.md` (approach A, the fragment ABI).

## Invariants & hazards (defense in depth)

This project deliberately builds many overlapping correctness layers (a
"Swiss-cheese" model: every check has blind spots, but stacked checks with
*different* blind spots make a bug clear them all very unlikely). The rules
below came out of a real, nasty bug — an MSVC-only, non-deterministic
wrong-result in cross-input REPL template instantiation, root-caused via CI
instrumentation (see `plans/archived/function-templates.md`).

- **A red test on ANY platform is a real bug — never route around it.** A
  one-platform CI failure you can't reproduce locally is NOT "flakiness" to
  revert or disable the feature over; it is a defect to root-cause. "Can't
  reproduce locally" raises the instrumentation bar, it never lowers the bug's
  reality. Multi-compiler / multi-platform CI exists precisely to expose UB and
  logical-identity bugs the dev allocator hides — lean into it.

- **MyLang is single-threaded — there is NO "I can't reproduce this bug."** No
  threads, no races, no timing nondeterminism. A failure is a pure function of
  (source commit, build config, inputs), plus at most ASLR — and ASLR only
  shifts a memory bug's *manifestation*, never its *existence*; ASan / valgrind
  are deterministic. So "I couldn't reproduce it" is NEVER an acceptable
  stopping point — it means you have not yet matched one of those inputs. In
  practice the miss is almost always **the commit**: build the failing CI run's
  EXACT `headSha` (a rebase diverges SHA *and* code, so a local same-named
  commit may already contain the fix) with the SAME config (RECYCLE+ASan for a
  RECYCLE-lane failure — plain ASan can miss an AST-node UAF), and it
  reproduces. Keep going until it does.

- **On a CI failure, read the logs of ALL failing jobs — never sample.** Do NOT
  look at one job, form a theory, and stop. Pull every failing lane's full log
  (`gh run view <id> --log-failed`) and read it — different lanes fail
  DIFFERENTLY and one of them usually hands you the answer. A real case: several
  lanes showed only a bare `Segmentation fault`, but ONE lane (the RECYCLE/ASan
  job) carried a complete AddressSanitizer use-after-free backtrace pinpointing
  the bug — and sampling the wrong lane turned a five-minute fix into a long,
  wrong "unreproducible heisenbug" hunt. Grep the FULL log for
  `AddressSanitizer`/`runtime error`/`Assertion`/backtrace frames, per job.
  **Where the log cannot be fetched** (a cloud session's proxy refuses the
  log and artifact hosts), read the job's ANNOTATIONS instead:
  `gh api repos/{owner}/{repo}/check-runs/<job id>/annotations`. Every job
  adds `.github/problem-matchers.json` after its checkout, so a compiler
  error or warning (gcc, clang, MSVC, the linker), a sanitizer report and a
  failed assertion become annotations, and `tests/run` prints an `::error`
  annotation with the end of each failed test's log (`gh_annotate`). Until
  2026-10-09 they held only "exit code 1": a Windows build stayed red for
  five pushes with no way to read why.

- **DO NOT BE LAZY. Do all the work, check everything, do not give up.** Every
  failing lane, every log, the exact SHA, the actual reproduction — not a
  plausible-sounding shortcut. Sampling one artifact, guessing from a partial
  read, declaring a deterministic bug "unreproducible", or handing back a theory
  instead of a proven root cause are all failures of diligence, not of skill.
  When the evidence and a convenient conclusion disagree, chase the evidence.

- **Never key a long-lived map by a raw AST-node pointer.** A `Construct *` is
  NOT a stable identity: the allocator recycles a freed node's *address*, so a
  map that outlives the node (e.g. across REPL inputs) can match a stale entry
  with a fresh node — a silent wrong-lookup, invisible to ASan (the memory is
  valid; the *identity* is wrong). Use a stable identity instead: the codebase's
  established ones are **`UniqueId *`** (interned names, never freed) and the
  **monotonic arenas** (`all_syms`/`all_funcs` — never truncated, only marked
  `pinned`). For nodes there is now **`Construct::node_id`** (a monotonic
  `uint64`; a clone gets a fresh one). The two remaining node-keyed maps
  (`id_sym`, `func_of_decl`, inferencer) are instead **scoped to one input**
  (cleared each `infer_input`) and re-resolved every pass, so no stale entry can
  survive — that combination is the fix for the bug above.
  **A `FuncDescriptor` pointer has the same hazard** (2026-11-07): a
  descriptor dies with its declaration when an optimizer drops a lambda,
  so a pointer stamped earlier (`CallExpr::callee_desc`) can name a later
  descriptor at the reused address. Such a stamp is a `DescStamp`
  (syntax.h), pointer plus `FuncDescriptor::serial`, trusted only when
  the live descriptor has that serial; a non-ASan build's bytecode
  differed from an ASan build's until it was.

- **`ML_CHECK` / `ML_CHECK_MSG` (`defs.h`) are the assertion layer.** Use them —
  not bare `assert` — to state an invariant the code RELIES ON but a wrong
  change could break: "this is impossible if the code is correct." They must be
  **side-effect-free**. They follow the C `assert()` exactly: active unless
  `NDEBUG`, i.e. gated by the **`ASSERTS`** build flag (defaults **ON for every
  build type**, debug AND release, in both build systems — so every build and
  every CI lane exercises the full net). `ASSERTS=0` defines `NDEBUG`, compiling
  both the C asserts and these away — the way to measure their overhead
  (`make OPT=1 ASSERTS=0` vs `make OPT=1`). When ASSERTS is on, the build also
  enables stdlib container hardening (`_GLIBCXX_ASSERTIONS` / libc++
  `_LIBCPP_HARDENING_MODE`). **Assert the right things:** logical
  invariants the sanitizers CANNOT see — a union/tag mismatch (reading the wrong
  active member is valid memory, wrong meaning), a refcount underflow, a state
  the type system should have made impossible, a stable-identity check. Do NOT
  add asserts for plain out-of-bounds / shift-overflow / use-after-free —
  ASan/UBSan already catch those, and a real *runtime* condition (bad user
  input, I/O failure, a genuine type error) must `throw` a proper `Exception`,
  not assert. Examples in place: the `flat_*()` union-kind checks
  (`sharedarray.h`), `intrusive_ptr::release` refcount-underflow
  (`intrusiveptr.h`), `pod_get`/`pod_set` field validity (`structtype.h`),
  `Frame::init` `frame_size <= 64` (`eval.h`).

- **`ML_VM_CHECK` (`defs.h`) — the VM's HEAVY per-op layer.** A separate, hotter
  tier than `ML_CHECK`, for invariants too expensive to run on every register
  access in a normal release: a **frame-slot bounds check** (`Frame::at(i)`, now
  used for *every* `frame->slots[i]` in `vm.cpp` and `eval.cpp` — the
  resolved-local path both engines share) and an **operand type-tag check** (a
  `th==i/f` operand must actually hold an int/float;
  `read_int_operand`/`read_float_operand`). This is the net for a
  **layout-dependent VM UB**: a bad slot index reads an *unconstructed* inline
  slot (`[size, 8)`) or an *out-of-range* one — a garbage `LValue` whose garbage
  type pointer crashes only on some toolchains — and the bounds/tag check turns
  that into a **loud, located** failure *everywhere* it occurs, not just where
  the garbage happens to be a bad pointer. Gated by `ML_VM_HARDENING` (the
  **`VM_HARDENING`** build flag: default ON for a debug build, OFF for a plain
  release; CI forces it ON in the *release* lanes — see *VM hardening* under
  "Build & run") **and** by `ASSERTS` (a no-op under `NDEBUG`). It was added
  after a rare, non-deterministic CI-only segfault at a VM inline test that
  reproduced under NO local tool (Release loops, ASan, UBSan, RECYCLE, valgrind
  memcheck — 100+ runs on the failing commit and HEAD): the bug spans a *range*
  of commits and is layout/toolchain-specific, so the response is *more
  instrumentation on CI* (this + the Linux core-dump artifact), not a bisect.
  `Frame` gained a `size` field (the constructed-slot count) for the bound.

- **The TREE-WALKER recurses on the C stack — Windows needs a bigger stack
  reserve.** The tree-walker (`do_eval`) recurses per call; the VM no
  longer does (the native call stack runs VM->VM calls inside ONE
  `vm_run_chunk` activation - C-stack depth is O(1) per activation, and a
  runaway recursion throws the CATCHABLE `StackOverflowEx` at the
  `MYLANG_VM_STACK` slot cap instead of crashing). The C++ recursion that
  remains under `-vm` is per BOUNDARY entry (a builtin callback re-entering
  the loop), not per call. Deep
  recursion (the ackermann test, deep `fib`) needs more than **Windows' 1 MB
  default** stack; Linux and macOS default to **8 MB**, which is why they never
  hit this. The **fix is a linker flag** — `CMakeLists.txt` sets
  `/STACK:8388608` (8 MB) for the MSVC build, giving Windows parity (legitimate
  provisioning for an interpreter, not a workaround). macOS gets 16 MB the
  same way (`-stack_size`, CMake and the Makefile) for the compile passes'
  per-level frames at the parser's nesting limit (#98, below), and so does
  WASI (the Makefile: `-z stack-size`, `--stack-first`). This was a
  **Windows-CI-
  only crash** the VM's ackermann test hit (exit 127), that **no Linux tool
  reproduces** (ASan and `ML_VM_CHECK` do not catch a stack-DEPTH overflow — it
  is not a slot-bounds bug); it surfaced only after P8 added a `try/catch` EH
  frame to `vm_run_chunk` (MSVC Debug's EH + `/RTC` + no-scoped-local-overlap
  frame is much larger than GCC/clang's, tipping it over 1 MB). **Complementary
  hygiene (keep the recursive frame lean anyway):** an op whose handler needs a
  sizable stack buffer puts it in an `ML_NOINLINE` helper (e.g. `vm_make_array` /
  `vm_struct_ctor` / `vm_make_struct_array_op` — the buffer lives in the HELPER's
  frame, alive only during that op, NOT reserved in every recursive
  `vm_run_chunk` frame), never inline in the `vm_run_chunk` switch. **To
  reproduce/measure a deep-recursion stack cost on Linux:** run `-rt` under a
  smaller stack (`( ulimit -s 1024 && ./mylang -rt )`) — ASan then reports a
  `stack-overflow in vm_run_chunk`; and `g++ -fstack-usage` (grep the `.su` for
  `vm_run_chunk`), optionally with `-fstack-reuse=none` to mimic MSVC's
  no-overlap frame (still an under-estimate — MSVC Debug's EH/`/RTC` overhead is
  extra).

- **`RECYCLE=1` — the adversarial allocator.** `make RECYCLE=1 TESTS=1` builds a
  `Construct` allocator (a size-keyed LIFO free-list, `syntax.cpp`) that hands a
  just-freed node's address straight back to the next allocation, so any
  "AST pointer used as a stable identity" bug manifests DETERMINISTICALLY under
  `-rt` instead of depending on the host allocator's luck (ASan-poisons the
  free window too, so a dangling read is still caught). It is a general stress
  tool for that whole class and a future-regression net. **Honest scope:** it
  did *not* by itself reproduce the specific cross-input bug above — the REPL
  test path retains its ASTs, so there were no intra-test frees to recycle; the
  per-input map clear is the guard there. It runs as a dedicated CI lane
  (`linux.yml`, `-DRECYCLE=ON`) and a local matrix entry — not a replacement for
  the structural fixes.

- **Reproducing an AST-node use-after-free: RECYCLE+ASan is the detector, and
  build the EXACT failing SHA.** A dangling `Construct*` UAF is fully
  DETERMINISTIC — MyLang is single-threaded, so it is never a race; the only
  variable is the allocator's address-reuse *pattern*, which decides whether a
  freed node's memory is poisoned at the stale read. **Plain ASan can MISS it**
  (its quarantine reuses the address before the read — a real case here passed
  under plain ASan even with `ASAN_OPTIONS=quarantine_size_mb=2048`), while
  **`make RECYCLE=1 TESTS=1 OPT=0` reproduces it 3/3** (immediate reuse + poison
  of the freed `Construct`). So reach for **RECYCLE+ASan**, not plain ASan, for
  any suspected node UAF. **And when a CI job fails, check out the run's exact
  `headSha`** (`gh run view <id> --json headSha`), not your local same-named
  commit: after a rebase the SHAs *and the code* diverge, so a local build can
  silently already contain the fix (this exact trap cost a long "unreproducible
  heisenbug" hunt — the local commit had the fix, the CI's pre-rebase SHA did
  not). No exotic tooling (a GCC plugin, etc.) is needed; the deterministic
  repro was there under the existing RECYCLE lane the whole time.

- **The VM body hook must not compile a chunk during compile-time folding.**
  `do_func_call`'s Phase-4 hook reads (and, via the never-hit safety net, can
  compile) a function body's `Chunk`, stamped on the `FuncDescriptor`. During
  `resolve_names` (AutoConst / the inliner's refold) the tree is STILL being
  mutated, so a fold that reached the hook would cache pointers into nodes the
  optimizer then frees → a UAF (exactly the bug above). Two layers stop it: the
  **`!ctx->in_const_eval()` gate** in `do_func_call` (a fold's ctx is rooted at
  the const `cctx`, so `in_const_eval()` is true and the hook is skipped) and a
  **`g_vm_executing` assert in `vm_func_chunk`** (set only inside
  `vm_compile`/`vm_run`), so any future fold path that slips past the gate
  fails LOUDLY instead of corrupting memory.

- **The ZERO-AST teardown proof (`vm_ast_teardown`, plans/vm-ast-free-
  runtime.md).** In every ASSERTS build (debug AND the default release; a
  no-op under `ASSERTS=0`), a `-vm` SCRIPT run destroys the ENTIRE AST between
  compilation and execution: `vm_compile` MOVES every `FuncDescriptor` +
  `StructTypeDef` into the `VmProgram` image (the in-memory shape of the
  future `.myv`), then the driver NULLs each descriptor's `decl` back-pointer,
  `root.reset()`s the tree, and ML_CHECKs `Construct::live_nodes == 0`. The
  Construct class `operator new/delete` (defined in all non-NDEBUG builds;
  the RECYCLE allocator maintains the same counter) count live nodes and
  `memset(0)` every freed node, so a residual `Construct*` anywhere reads
  zeroed, freed memory — a loud crash, never a silent dependence. The REPL
  and the `-rt` harness retain their ASTs by design (`vm_execute` =
  compile+run with no teardown); `mylang.cpp` owns the `VmProgram` OUTSIDE
  the try block for the same reason `root` is out there — an uncaught struct
  exception's payload references its (now program-owned) `StructTypeDef`.

- **CI maximizes correctness checks (it does not time anything).** Every CI lane
  builds with `ASSERTS` on (C asserts + `ML_CHECK` + stdlib container
  hardening) **and `VM_HARDENING=ON`** (the `ML_VM_CHECK` per-op tier — so even
  the **release** lanes, where a local release runs *without* it, get the
  frame-slot bounds + operand type-tag checks), Debug lanes add ASan + UBSan,
  UBSan runs with `-fno-sanitize-recover` (a finding ABORTS, so it can't
  print-and-still-exit-0 past the exit-code check), and there is a `RECYCLE=ON`
  lane. Slower is fine — performance is measured separately (`bench/`, a plain
  `make` release, which is NOT hardened). Adding a new check here is cheap
  insurance; reach for it.

- **CI core-dump capture (`linux.yml`).** Both Linux jobs (the Debug/Release
  matrix and the `recycle` lane) enable core dumps (`ulimit -c unlimited` + a
  `core.%e.%p` pattern in the build dir) before `-rt`, and on ANY failure a
  `Backtrace on crash` step installs `gdb` and prints `thread apply all bt full`
  from each core to the log, while an `Upload crash artifacts` step
  (`if: failure()`) uploads the core **and the exact binary** as a downloadable
  artifact. So when the rare layout-dependent VM crash DOES occur on CI it is
  immediately debuggable (a real backtrace, an offline-loadable core) instead of
  a bare "Segmentation fault". This is the deliberate response to a
  can't-reproduce-locally bug: *raise the instrumentation bar on CI*. (A blind
  loop-`-rt`-N-times was rejected — it burns CI without improving the odds much;
  the `VM_HARDENING` checks, which fire on the bad access itself rather than
  only when its garbage is a bad pointer, are the higher-value catch.)

## Recipes

### Adding a builtin
1. Implement `EvalValue builtin_xxx(EvalContext *ctx, ExprList *exprList)` in
   the appropriate
   `src/builtins/*.cpp.h`. Builtins get **unevaluated** argument expressions —
   evaluate each yourself
   with `RValue(exprList->elems[i]->eval(ctx))`, and validate arity
   (`InvalidNumberOfArgsEx`) and
   types (`TypeErrorEx`), passing the argument's `start`/`end` `Loc`s for good
   error messages.
2. Register it in `types.cpp`: `make_const_builtin(...)` in the `const_builtins`
   map if it is pure and
   safe to run during const-eval, otherwise `make_builtin(...)` in the
   `builtins` map (runtime only —
   I/O, `rand`, mutation, `exit`, …). Const builtins are what const-folding is
   allowed to call. **A builtin that inherently needs the AST** (like `show()`,
   which decompiles it) should instead be a **dev-only builtin**:
   `make_dev_builtin(...)` — it registers like `make_builtin` but records the
   name in `g_dev_builtin_ids`, so the inferencer (`reject_dev_builtins`) makes a
   SCRIPT call a compile-time error while the REPL / test harness (which set
   `g_dev_builtins_allowed`) allow it. This keeps the AST out of serialized
   script bytecode. **A test INSTRUMENT that must run under BOTH engines**
   (`refcount(x)`, the use-count of a reference read in place) uses
   `make_dev_builtin_lv<...>` instead — the lvalue ABI both engines
   share (`CallBuiltinLV` in the VM), plus the dev-only reservation.
   **A builtin whose argument is a NODE property (never
   evaluated — `defined`/`isconst`/`isconstdecl`) must additionally be wrapped
   in `mark_lazy_builtin(...)`** at registration: a script may only CALL it
   directly — using the name as a VALUE is a compile error (the F1 rule; an
   indirect dyn call could never reproduce the lazy semantics AST-free).
3. Document it in `README.md` (const vs. non-const section) and add a test in
   `src/tests.cpp`.

**⛔ A HIGHER-ORDER BUILTIN CALLS ITS CALLBACK THROUGH `VmInvoker::call`,
AND THROUGH NOTHING ELSE (2026-08-14).** Construct one `VmInvoker inv(ctx,
funcObj, exprList->start)` outside the loop and write `inv.call(args...)`
per element —
passing the arguments in whatever C++ types you already hold (a flat
array's raw `int_type`, an `EvalValue`, a `SharedStr`). `call` boxes each
argument exactly ONCE and picks the tier itself: the prepared window
(one boundary frame for the whole loop) or `eval_func` when there is no
activation to run one on. Do NOT hand-roll the
`inv.ready() ? inv.invoke(argv, n) : eval_func(...)` ladder — all five
existing sites did, each slightly differently, and the shared entry is
what stops the sixth from inventing a sixth spelling. The third
argument is the BUILTIN CALL's site (its argument list's start, which
every engine has): a callback has no call op of its own, so it is what
names the callback's backtrace frame - without it the frame was captured
loc-less and its caller rendered "at line 0" in every engine (#44). It
is required, not defaulted, for that reason. It is also a
measured win, not just tidier: reaching the invoker through a
`cmp2(EvalValue, EvalValue)` helper made `sort` box each operand TWICE
(once for the helper's parameters, once into the argv), and removing that
double boxing read −16.2% instructions and 0.89x wall clock on
34_sort_custom_cmp. **An all-SCALAR argument list is written straight
into the callee's window slots** (`VmInvoker::call_scalars`, #97,
2026-09-25: 34 -16.1% Ir, 0.82x wall; `cb_raw` in `MYLANG_JITSTATS`).
A flat array's element reaches it through `inv_call_elem` (arr.cpp.h).
**It pays only when it REPLACES a boxing**: `make_dict`'s key is boxed
anyway to become the dict key, and binding it raw on top measured +5
Ir per call on 67 - so that site stays boxed, on purpose. After a raw
bind the post-call release scan reads `Chunk::ref_slots_raw` (ref_slots
with no parameter seeds - only the body's own writes can leave a
reference); the two lists come out of ONE `compute_ref_slots` call and
the bytecode splice extends both, so no site can derive one and not
the other (#97 CB5). A builtin that only asks whether the callback's
result is TRUE (a comparator, a predicate) calls `inv.test(...)`, which
reads it in place and releases a reference result there (#97 CB7).
**test()'s scalar path is INLINE (#84, `src/vminvoke.h`, included by
types.cpp and vm.cpp):** bind, ONE fragment call (`jit_enter2`, rax:rdx)
and the result read sit in the builtin's loop - for a body whose every
return is an int or a bool (`Chunk::ret_truth_regs`) the truth is the
payload the boundary return leaves in rdx, on the inline arm and after
the C++ tier alike. ⛔ ONE CALL PER ELEMENT is the rule that governs it:
when the inline function outgrew GCC's budget it became an out-of-line
clone again (+12% Ir), and forcing it inline at every comparator site
cost +17% cycles - keep it small, never let a second call appear.
⛔ That was built in four shapes on 2026-08-14 and REJECTED at 1.20x
slower - on a WSL2 box with no PMU, where "front-end/layout" could only
be guessed. On native hardware the path is BACKEND-bound (top-down
counters), and a SAME-BINARY A/B around the path - identical layout -
measured -23% cycles. **When a result is better on every simulated
metric and worse on the clock, measure top-down on the real CPU and
A/B inside ONE binary before concluding "layout"**; the record is in
`plans/top5-cpp-gap.md`.

**Memory safety with user callbacks.** A builtin that drives a sort/search with
a *user-supplied* callback must not assume the callback is well-behaved — it is
arbitrary script code. In particular `sort(arr, cmp)` (`builtins/arr.cpp.h`)
uses a **hand-rolled iterative heapsort**, not `std::sort`, for the
custom-comparator path: `std::sort`'s unguarded partition/insertion reads off
the ends of the buffer when the comparator isn't a strict weak ordering (a
heap-buffer-overflow reachable straight from a script), whereas the heapsort's
`sift_down` index strictly descends — so it terminates for *any* comparator —
and only ever indexes within `[0, n)`. It is hand-rolled rather than
`std::make_heap`/`std::sort_heap` because MSVC's debug STL wraps those in
comparator-validity instrumentation that *hangs* on a non-ordering comparator.
The default (no-comparator) path keeps `std::sort` — its `operator<` is a valid
ordering for homogeneous types and throws `TypeErrorEx` for incomparable ones.
Keep this distinction if you touch sorting or add another callback-driven
algorithm. **The callback may also MUTATE the container being walked (#49,
2026-09-25)** - five builtins read an array's length ONCE and indexed past
its end after a `pop()` in the callback (`find`, `map`, `filter`,
`make_dict`, and `sort`'s heapsort), and `map`/`filter` over a DICT walked
an `unordered_map` the callback had just erased from (ASan UAF). The rule
now: an ARRAY walk re-reads `size()` every step (`sum`'s key loop already
did, #43); a DICT walk iterates a SNAPSHOT of its pairs taken before the
first call; `sort` checks after every comparison that the array's length
and storage kind are unchanged and raises `InvalidArgumentEx` otherwise
(a strs array promoted by a non-string write DESTROYS the vector the sort
holds a reference to). A new callback-driven builtin must pick one of
these three, never a cached bound or a live iterator.
**⛔ AND A FOREACH BODY IS THE SAME HAZARD, WITH THE SEMANTICS NOW
IN THE LANGUAGE (#53, 2026-09-25; README *Modifying the container
during the loop*).** An ARRAY loop runs over the length at its start,
reads each element when its turn comes, and raises OutOfBoundsEx at
the container when the body removed the next one - or, since #53
OPTION 1, when it MOVED any element (pop / erase / an insert not at the
end, through any alias or call): **every op that shifts elements IN
PLACE must call `SharedArrayObj::note_shift()`** after its slice detach
(today: `builtin_pop`, `builtin_erase_arr`, `builtin_insert_arr`); a
new shifting op that forgets it lets a loop skip an element silently,
since only the SHIFT EPOCH sees a shift that restores the length. The
loop records `fe_mark()` (-1 for a slice view, which never shifts while
it is one; once another name materialized the slice under the loop, the
loop's handle moved with it and `fe_shifted` reads the fresh storage's
epoch) and
tests it per step - in C++ for the tree-walker and ForeachDynNext, as
`ArrEpochMark`/`ArrEpochCheck` in the VM and JIT, emitted only when
`struct_fe_body_inert(body, shift_only)` cannot prove the body
harmless. And EVERY foreach
element load re-checks the CURRENT length (the TW loop, LoadElemInt/
Float/Value as always, LoadElemBool and LoadStructElemV since #53,
ForeachDynNext's array bodies through an `oob` flag so the specialized
bodies stay throw-free, the unpack core), and the struct DIRECT read
(`p.x` off the array bytes at every use) is allowed only for a body
`struct_fe_body_inert` (codegen.cpp) proves cannot change any array or
run program code - otherwise `p` is bound whole, a COPY. A DICT loop
walks a **`DictObject::Cursor`** (shareddict.h): live until the body
RESTRUCTURES the dict, then a snapshot of the remaining keys, each
looked up when its turn comes. **Every structural change - a new key,
an erase - snapshots the linked cursors first (`will_restructure()`),
and since #53 part B that is ENFORCED BY THE TYPE, not by convention:
the map is private, `get_ref()` hands out a CONST reference only (a
`static_assert` in types/dict.cpp.h pins it), the hook is private, and
a mutation goes through `insert_new` / `insert_if_absent` /
`erase_key` (each calls the hook, and only when a key is really added
or removed), `find_mut` (a mutable ITERATOR for a VALUE store into an
existing entry - no snapshot; it cannot add or remove a key) or
`build_emplace` (a fresh dict under construction, ML_CHECKed
cursor-free).** A new site that needs another mutation adds a method
there; do not hand out the map. The cursor's `ML_CHECK` on the map size
stays as the tripwire. **Callback handle lifetime:** when a builtin keeps a raw
`FuncObject *` to the callback, the `shared_ptr` that owns it must outlive every
call — an inline lambda (`find(a, x, func(e)=>…)`) has *no other owner*, so a
raw pointer extracted from a `RValue()` temporary that goes out of scope before
the loop is a use-after-free (the `find()` key-func bug: the handle was pulled
out inside the `if (3 args)` block but used after it; fixed by holding a
`shared_ptr` for the whole call). Bind the owning value at the same scope as the
use, or copy the `shared_ptr` to keep it alive.

### Adding a value type
Touch all of: the `TypeE` enum (`type.h`) — mind the trivial/non-trivial
position vs. `t_str`; the
`TypeToEnum` specialization + `ValueU` union member (`evalvalue.h`); the
`TypeNames` and `AllTypes`
arrays (`types.cpp`, kept index-aligned with `TypeE`); and a new `TypeXxx` class
overriding the
needed virtuals in `src/types/xxx.cpp.h` (extend `TypeImpl<T>` for non-trivial
types to inherit the
type-erased lifecycle ops). Then `#include` the new `.cpp.h` in `types.cpp`.
**A non-trivial type whose payload is a pointer to a `RefCounted` object
joins `elemv_inline_ok`'s list in jit.cpp** (the RefCounted offset must
be 0): every inline JIT tier copying a reference retains it by
`inc [pointee]` whatever its type, and BoxObj met those tiers unverified
from class step 3 to step 4.

### Adding an operator or keyword
Add to the `Op`/`Keyword` enum and the matching `OpString`/`KwString` array
(keep indices aligned),
wire it into the right `pExprNN` level (or `pStmt`) in `parser.cpp`, add the
`do_eval` behavior (a new
`Type` virtual for an operator, or a new node in
`syntax.h`/`syntax.cpp`+`eval.cpp` for a statement),
and cover it in `tests.cpp`. A **new `Construct` node must also implement
`clone()`** (pure virtual) — usually a few lines using the shared helpers;
omitting it is a compile error. **It must also stamp its `ConstructType`
tag** (#102, 2026-08-25): the compile-pass walkers (`Inferencer::
for_each_child`, the resolver's `for_each_child` / `for_each_child_slot`
/ `fmi_children`) dispatch on `Construct::ct` with EXHAUSTIVE switches —
no `default`, so `-Werror=switch` fails the build until the new kind is
classified in each — and the `Construct` ctor ML_CHECKs the tag is not
`other`, so an unstamped class aborts `-rt` on its first construction.
This replaced the walkers' dynamic_cast chains, which were ~86% of
compile Ir, and increment 2 then converted the per-node LADDERS inside
the passes the same way - `ctag(e) == ConstructType::x` is exactly
`dynamic_cast<X *>(e) != nullptr` for a leaf class (ctag is null-safe:
null -> `other`, which no real node carries), so ~400 guarded arms in
inferencer/resolver/codegen became tag tests via a scripted transform
restricted to leaf classes and double-eval-safe operands. Casts to a
BASE whose subtree is not a tag range (MultiElem/Literal) or to a
CallExpr SUBCLASS (Direct/Cached/DirectBuiltin - they share the `call`
tag) stay dynamic_cast. Total: 139.7M -> 23.8M on 83's compile, -83%.
**The forms that BIND the result went next (2026-11-11): `if (auto *x =
dynamic_cast<const X *>(e))` is `node_cast<const X>(e)`** (syntax.h) -
a tag compare for a class with a `NodeTag` row, which a `final` node
class (and CallExpr) has; a class with no row does not compile, and an
ML_CHECK compares every answer with the dynamic_cast's in each build
with assertions, so a wrong row aborts by name. 474 sites, emitted code
identical corpus-wide (-vd 292/292, vdjcmp 225/225). It was done for the
COVERAGE UNIVERSE: dynamic_cast tests its operand for null first, a
branch gcov charged to every call site and almost no operand could
take - about 1,000 uncoverable elements. **A new `final` node class
gets a `NodeTag` row; write `node_cast`, not a leaf dynamic_cast.**
The two family BASES whose subtree is a CONTIGUOUS tag range,
`SingleChildConstruct` and `MultiOpConstruct` (`is_single_ct` /
`is_multiop_ct`), go through it too since 2026-11-12 (`NodeIs`, 23
sites; -vd identical over 300 programs): a new class joining either
family must take a tag INSIDE its range, or the ML_CHECK aborts.

## Conventions

- **MyLang is a NEW, actively-evolving language — nothing is written in stone;
  FIX the design, don't work around it (maintainer-set, 2026-07-22).** The
  language is not perfectly designed and is changing right now. When you hit a
  problem whose real root cause is a language/design wart, do NOT silently code
  around it — **PROPOSE the design change GENTLY to the maintainer (never do it
  ALONE / unilaterally)**, ideally with a "for now" fix plus a note to reconsider
  the interface later. Concrete example that set this rule: nativizing
  `CallBuiltinV` in the JIT tripped over `InvalidNumberOfArgsEx` /
  `InvalidArgumentEx` being **non-runtime** (non-script-catchable, `DECL_SIMPLE_EX`)
  exceptions that the native code's `RuntimeException`-shaped conveyance could not
  carry (→ `std::terminate`). The RIGHT fix was not to widen the native code to
  support non-runtime exceptions, but to **make those two exceptions inherit from
  `RuntimeException`** (`InvalidArgumentEx` is inherently DYNAMIC so it belongs
  there permanently; `InvalidNumberOfArgsEx` is a *for-now* move — the deeper fix
  is to give builtins FIXED arities, e.g. split `write(str[, file])` into
  `write(str)` + `fwrite(str, file)`, so arity becomes a COMPILE-time check and
  the runtime throw disappears). The bar: surface the language-level option,
  recommend, and let the maintainer decide — same as any design fork.

- **⛔ CLAUDE OWNS THE CASE MATRIX AND THE MAP (maintainer-set,
  2026-08-02).** The maintainer runs this as a SIDE PROJECT with limited
  time, and deliberately holds LESS context than Claude does about the
  work in flight. Waiting for him to discover a hole is a failure of the
  arrangement — the motivating case: the inline element-store tier landed
  for INT and the float twin silently kept paying ~85 Ir per element
  until HE noticed. Therefore:
  - **When a change implements case X of a design, ENUMERATE the sibling
    cases before calling it done**: type variants (int/float/bool/str/
    dyn), op variants (load/store, single-level/nested, plain/compound),
    engine variants (tree-walker/VM/JIT), creation vs mutation. Finish
    the cheap ones in the SAME change; for the rest, END THE REPORT with
    the explicit remaining-cases list and tracked tasks — UNPROMPTED.
    "If we did it for X, either do it for Y or say Y is missing."
  - **After each approved task, PROACTIVELY propose the next steps that
    fit the same design** — including "there are N cases left to reach
    the coherent state that unblocks the next level", when that is the
    truth. Draw the whole map, honestly sized.
  - This does NOT license unilateral scope-widening. The rule below
    ("the maintainer prioritizes") stands: he sequences the work and
    signs off on new directions. The division of labor is: **Claude
    draws the map — completely; the maintainer picks the route.**
    PARITY within an already-approved design (the float twin of a landed
    int tier) is in scope by default; a NEW design is not.
  - A task report that lands case X without the sibling-case list is an
    INCOMPLETE report, the same way a behavior change without its README
    update is an incomplete change.

- **⛔ MyLang DOES NOT CODEGEN WHAT THE C++ STANDARD LIBRARY ALREADY
  DOES (maintainer-set, 2026-08-14).** A builtin's ALGORITHM stays
  hard-coded C++ - `std::sort`, the hash map, the string search. Do not
  propose, and do not build, a JIT that EMITS a specialized copy of one
  (a sort generated per comparator call site, a map/filter fused into
  its callback). The maintainer's words: *"overkill for MyLang"*, and
  *"I don't want MyLang to produce with codegen implementations of
  everything that already exists in the C++ std library."*
  **THE CONSEQUENCE IS A PERMANENT, ACCEPTED ASYMMETRY**, and it is why
  bench/cpp is written the way it is: `std::sort` INLINES its comparator
  and `builtin_sort_lv` structurally cannot, so the C++ twin is required
  to hand its comparator to a `noinline` helper as a `std::function`
  (see plans/archived/bench-fairness.md, the 2026-08-14 reversal). The
  fairness fix goes on the BENCH side because the implementation is not
  going to change.
  **WHAT IS STILL ALLOWED, and the line is worth stating precisely:**
  making the CALL CHEAPER is not reimplementing the algorithm. A typed
  callback entry - entering a proven `(int,int)->bool` comparator with
  two raw `int_type`s instead of two boxed `EvalValue`s bound through
  the generic parameter path - leaves `std::sort` exactly where it is
  and still calls the comparator once per comparison. That is in scope.
  Emitting the sort is not.
- **THE MICRO-STEP ORDER INSIDE A TASK IS YOURS — DON'T ASK
  (maintainer-set, 2026-08-14).** The maintainer sequences work at the
  HIGH level: optimization vs feature vs test coverage, and which task
  comes next. Inside a task he has already chosen, the order of the
  small steps is Claude's call, and the criterion is **whichever order
  makes the work EASIER TO EXECUTE** — not which reads better in a
  report. If the NET RESULT of the task is the same, do not stop to ask
  permission to reorder.
  The case that set this: the call-window work needed its
  correctness ORACLE rewritten before the thing it verifies could
  change (the test rests on a field the change deletes), i.e.
  test-then-build instead of build-then-test. That was surfaced as a
  fork for the maintainer; it is not one. Rewriting the oracle first IS
  part of the task, so just do it in that order.
  **What still goes to him:** a change to the LANGUAGE or the
  ARCHITECTURE, a new direction, dropping a piece of the task, or a
  result that contradicts the task's premise. Not "may I do step B
  before step A".
- **DON'T pick work by "highest value" — the MAINTAINER prioritizes; YOU pick
  the SMALLEST step that makes progress in the chosen direction
  (maintainer-set, 2026-07-19).** When deciding what to do next, do NOT rank
  candidate tasks by estimated value/impact and choose the biggest win — that is
  the maintainer's call, made on what is valuable to HIM. Your job, within the
  direction he has set, is to take the SMALLEST incremental step that makes real
  progress toward the goal (and keeps the tree green + tested). So when asked
  "what next," propose the smallest concrete progress step in the CURRENT
  direction — not a detour to a higher-value-but-different task. (This came up
  when, asked for the next native-function step, the response drifted into a
  higher-value value-model profiling detour instead of the smaller native-call
  foundation step. Wrong: stay in the maintainer's chosen lane and shrink the
  step.) Surfacing a value observation is fine; re-prioritizing on it is not.

- **NEVER do anything LAZILY unless the maintainer explicitly asked for it.**
  As a decision heuristic, ~95% of the time on THIS project the right call is
  the NON-lazy one — so default to non-lazy / deterministic / upfront, and only
  consider a lazy design after explicit sign-off. (The "95%" describes how to
  bias YOUR choices, NOT a fraction of the work.) Do NOT introduce
  lazy/on-demand/first-touch computation, caching, compilation, or allocation on
  your own initiative; if one seems warranted, PROPOSE it, get sign-off first.
  The ONLY approved lazy exception to date is the **per-frame pure-call cache**
  (a lazily-populated `PureCache`, sound because frame-scoped — see recursion),
  reviewed + approved case-by-case. **The former lazy-VM-compile deviation is
  FIXED:** the VM now compiles EVERY function body to its `Chunk` UPFRONT
  (`vm_precompile_all`, run by `vm_compile`), so the AST is 100% bytecode
  before the VM runs (full AOT); `do_func_call` reads a precomputed
  `FuncDescriptor::vm_chunk` and never compiles at call time (the old lazy
  `min_args_cache` is gone too — `min_args` computes at `sync_params`). When
  in doubt: upfront, not lazy.

- **The TYPE MODEL is C++ (static everywhere), with `dyn` as the one variant.**
  Every type is decided at COMPILE time and NEVER changes at runtime. `var` is
  C++'s `auto` — a statically-inferred concrete type, not a dynamic slot. A
  function with un-annotated params is a TEMPLATE, monomorphized per concrete
  call signature (like a C++ template), so `foo(x)` called with `int` and with
  `str` is two separate typed instances. **`dyn` is the ONE variant type — big,
  fat, and slower** — the deliberate escape hatch: a `dyn` variable's STATIC
  type is `dyn` forever (it does NOT change), but the runtime VALUE it holds may
  be a different concrete type moment to moment (checked at runtime; a mismatch
  is a runtime error). So "types don't change" holds even for `dyn`: the type
  stays `dyn`, only the boxed value's dynamic type varies. This is WHY it ALL
  AOT-compiles upfront (all types + template instances — incl. a `dyn`
  instance — known before any bytecode runs) and why a native op must have
  BOTH a typed fast tier and a boxed `dyn`/variant tier, never an AST fallback.

- **A breaking language change must update `samples/` too, in the SAME change.**
  The extensionless scripts in `samples/` (`fib`, `gcd`, `loop`, `phonebook`,
  `primes`, `primes2`, `rand_sort`, `shopping`, `strloop`, …) are part of the
  codebase, not throwaway demos — they are the human-facing showcase of the
  language and must always run. When a change alters script-visible behavior
  (a removed/changed keyword, a stricter rule, a new error condition), run every
  sample and fix any that broke, in the same commit as the change (alongside the
  `README.md` update — see the doc-sync rule at the top). Verify with the actual
  interpreter, not by eye; some samples are interactive (`phonebook` reads
  stdin), so a bare run "erroring" may just be the script's own handling of
  empty input, not a regression — distinguish a MyLang `Exception`/compile error
  from the script's own output. (A sample that was ALREADY broken by an earlier,
  unrelated change is a separate bug to fix on its own, but don't let a breaking
  change ADD to the pile.)

- **Incremental is fine; ending in a half-measure is not.** Landing a feature in
  stages — even with temporary duplication or a stubbed corner — is welcome, as
  long as the *task* ends at a proper solution. Don't stop at "works but
  duplicated/limited" and call it done; either finish the clean version or
  leave a written, tracked follow-up that says exactly what remains. A specific,
  non-negotiable instance: **the named-argument syntax must never cost an
  optimization.** A named call has to be optimized (const-fold, inline,
  specialize) *identically* to the positional call it desugars to — if a name
  ever disabled a fold that the positional form would get, the feature is a
  regression and would be better not used at all. Hold any sugar to the same
  bar: it may add spelling, never subtract capability.
- **ASK before reverting a working optimization the maintainer asked for, even
  if it measures perf-neutral.** (Maintainer, 2026-07-19.) If an optimization is
  CORRECT (tests green) and the maintainer requested it (or it came out of
  fulfilling their request), do NOT unilaterally revert it just because a
  measurement says it's neutral — PRESENT the data and ASK. They may want it
  kept anyway (it's a building block — e.g. a native dict store is a prerequisite
  for the model flip), or want it IMPROVED (extend its reach), not dropped. This
  compounds with the "distrust a surprising result" rule above: the very
  measurement that says "neutral" may itself be the noisy/unproven artifact — a
  perf-neutral finding is exactly when you should double-check before acting on
  it. (Concrete case: the native dict store was reverted as "0%", which turned
  out to be measurement noise hiding a real ~6.5%.)
- **Interactive `git rebase -i` is permitted in this repo** (the environment's
  general "no interactive flags" restriction is waived here by the maintainer) —
  use it to keep history clean / bisectable, e.g. squashing a fix into the
  commit that introduced the bug. Drive it non-interactively from an agent with
  `GIT_SEQUENCE_EDITOR` (rewrite the todo) and `GIT_EDITOR` (supply messages).
  `exp-work` is a topic branch whose history may be rewritten freely.
- **Never edit a source file while a build that compiles it is running.** A
  background `make`/`cmake` reads `src/` AND writes dep files (`.d/`) as
  it goes; editing during that window makes it compile a half-written file or
  corrupt a dep, producing a *bogus* "BUILD FAILED" that looks like a real
  regression and wastes a debugging cycle. Serialize: let a background build (or
  the test matrix) finish before touching sources, or run it in a separate
  `BUILD_DIR` / worktree. Docs (`CLAUDE.md`, `README.md`, plans) are not
  compiled, so editing those during a build is fine.
- **Every line stays within 80 columns** — code, comments, and the Markdown
  docs (`CLAUDE.md` included). Wrap long expressions; put a comment that would
  overflow on its own line above the code instead of trailing it. (A few legacy
  files predate this and still have long lines; hold new or edited code to 80.)
- C++17, `-Wall -Wextra -Wno-unused-parameter`, compiled with `-fwrapv` (signed
  overflow wraps — and
  is *relied upon*; don't "fix" wrap-dependent arithmetic).
- **Compiler warnings must be ADDRESSED, not SILENCED — the build stays
  warning-clean on ALL THREE CI compilers (g++, clang, MSVC).** A warning is a
  real signal; fix the ROOT CAUSE, never suppress it with a `#pragma`, a
  `-Wno-...` / `/wd####` flag, `_CRT_SECURE_NO_WARNINGS`, or a cast / `(void)`
  that hides it. When a warning looks like a false positive, make the INTENT
  EXPLICIT (which also documents it) instead of disabling the diagnostic — e.g.
  a `-Wmissing-field-initializers` on aggregate-initializing a struct with an
  anonymous union → give the struct a **constructor** that inits every member
  (done for `Builtin`); a `-Wextra` "base should be explicitly initialized in
  the copy constructor" → **name the base** in the init list (`FuncObject`'s
  copy ctor lists `RefCounted()` for "a clone owns a fresh count").
  **MSVC is stricter about narrowing than g++/clang** (silent under the project
  flags): `C4244`/`C4267` (`int_type`/`size_t` → `int`) are fixed by widening
  the target param to `int_type` where it is a slot/index (`Frame::at`, the VM's
  `write_*_slot`, `disasm`'s `reg`/`arglist`, `vm_struct_field_*` — a widening
  call is warning-free everywhere) or an explicit `static_cast<int>` at a
  one-off site; `C4996` (MSVC deprecating standard `getenv`) by a cross-platform
  wrapper (`env_get`, `_dupenv_s` on `_WIN32`), NOT `_CRT_SECURE_NO_WARNINGS`.
  After any
  change a clean `make clean && make` must show ZERO warnings on g++ AND clang
  (`make CXX=clang++`); MSVC's set is only visible on the Windows CI lane, so
  read its log after a build-touching change.
  **WINDOWS IS LLP64: `long` is 32 BITS there** (64 on Linux/macOS), so any
  `long`-typed conversion of an `int_type` value SILENTLY behaves differently
  per platform — no warning, no test failure until the Windows lane runs.
  `parser.cpp` parsed integer literals with `stol`, which made every literal
  in `[2^31, 2^63)` a "Integer literal out of range" SYNTAX ERROR on Windows
  alone (`const BIG = 4611686018427387903;` compiled everywhere else). Use
  **`stoll`** — or the `sizeof(int_type)`-dispatched `if constexpr` chain that
  `int()` (builtins/num.cpp.h) already uses, which is correct — and then
  range-check the fit into `int_type`. The reason nothing caught it: the only
  literal-range test used a value beyond `2^63`, which EVERY platform
  refuses; when testing a LIMIT, cover the range on BOTH sides of it.
- Every file starts with `/* SPDX-License-Identifier: BSD-2-Clause */`.
- Core typedefs (`defs.h`): `int_type = intptr_t`, `float_type = double`
  (printf/snprintf with `%f`/`%.*f`; the comment warns to update the format
  strings and math builtins if you change it). `double` (not `long double`)
  keeps `EvalValue` small — long double's 16-byte alignment padded it from 40
  to 48 bytes, inflating array memory traffic and every value copy — matches
  Python's float, and uses the faster double libm. `size_type = uint32_t`
  (`size_t` on MSVC).
- No third-party dependencies, ever — that's a hard design constraint of the
  project, including for the
  test harness. Don't introduce one.
- **No arbitrary copy-paste from other open-source projects.** Code must be
  **original**. Do NOT paste a snippet from a copyrighted project even when its
  license is permissive; a comment labeling code as `"<project>-style"` is
  itself a red flag that it was copied. If a piece of logic is genuinely needed
  from elsewhere, two acceptable routes: **(a)** reimplement it from scratch (a
  short algorithm — a hash mix, a formula — is best rewritten originally, or
  taken from a clearly **public-domain / CC0** reference such as SplitMix64;
  mathematical constants like 2^64/phi or a hash prime are facts, not
  copyrightable); or **(b)** bring the upstream code in *deliberately and
  legally*: first confirm its license is **compatible with our BSD-2-Clause**
  (MIT/BSD/ISC/Apache-2.0/BSL-1.0/public-domain are), then add a **`NOTICE`**
  file at the repo root naming the project, pasting its **full license text**,
  and stating **which file(s)** use it, and attribute it at the use site.
  **Evaluate (b) with the maintainer before doing it** — it is the exception,
  not the default; prefer (a).
- When implementation behavior and the README disagree, treat it as a bug to
  surface, not a silent
  choice to make — the README is the spec.

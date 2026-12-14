/* SPDX-License-Identifier: BSD-2-Clause */

#pragma once

#include "syntax.h"
#include <cstring>   /* memcpy - the packed flit accessors (B3) */

#include <memory>    /* unique_ptr - the per-site callee cache cells */
#include <vector>

/*
 * The runtime bytecode for the -vm execution engine (see plans/archived/bytecode-vm.md).
 * The VM consumes the ALREADY-OPTIMIZED AST (post infer / resolve_names /
 * specialize_types) and lowers it to a flat instruction list, removing the
 * tree-walker's per-node virtual-dispatch tax. It is built strictly
 * incrementally - ORIGINALLY behind AST-fallback opcodes that ran the WHOLE
 * language from day one while native opcodes replaced them one tested step at
 * a time; those fallback ops are since DELETED: the codegen is NO-FAIL (every
 * construct lowers natively, or compilation refuses with NotLoweredEx), so no
 * op can re-enter the AST.
 *
 * Phase 0: fallback + Halt. Phase 1 adds native control flow (Jump /
 * the since-deleted LoopBackEdge). Phase 2 adds a REGISTER machine over the frame
 * slots (the VM's registers ARE the resolved-local slots, so there is no value
 * stack) with native int ops (IntBin / JumpUnlessIntCmp) and fused
 * superinstructions, so a resolved-local int scalar loop runs with no
 * tree-walker fallback. See plans/archived/bytecode-vm.md.
 *
 * (Named OpCode, not Op: `Op` is already the operator enum in operators.h.)
 */
/* P8 Inc 2b: the pending action a `finally` block must resume after it runs (a
 * SetPend value; EndFinally consumes it). `normal` falls through; `reraise`
 * re-raises the in-flight vm_exc; `ret`/`brk`/`cont` (Inc 2c) resume a flow
 * signal that crossed the try. */
/* The pending action the SHARED finally block resumes. A return/break/continue
 * crossing a try INLINES its own finally copy (Inc 2c), so only the try's
 * normal and reraise (exception) exits reach the shared finally - just these
 * two. */
enum class Pend : unsigned char { normal, reraise };

enum class OpCode : unsigned char {

    /* Unconditional jump: pc = `target`. */
    Jump,

    /* (LoopBackEdge - the Phase-1 flow-consuming back edge - is DELETED:
     * since the no-fail codegen removed every fallback body, nothing set a
     * brk/cont/ret FlowState inside a chunk, and codegen had already
     * stopped emitting it. Native loops branch with Jump/JumpUnless*;
     * `return` is ReturnV. See plans/archived/vm-native-call-stack.md Phase A.) */

    /*
     * Native 3-address int op (register machine): slot[target] = a <aop> b,
     * where a/b are Operands (a frame slot or an int immediate) and aop is an
     * arithmetic/bitwise Op. `node` carries the source statement's Loc for a
     * div/mod-by-zero error. No value stack - operands and result are frame
     * slots. This is what `s += i` / `i++` compile to.
     */
    IntBin,

    /*
     * A DYN/general inc-dec STATEMENT `--d`/`d++` on a scalar slot: `target` =
     * the slot, `target2` = the slot KIND (0 local / 2 capture), `a.lit` = 1 for
     * `++` / 0 for `--`. Reads the value, THROWS TypeErrorEx (loc side table) if
     * it isn't int/float — inc-dec is int/float-ONLY, unlike a compound `+= 1`
     * (which would concat a string) — then applies ±1 and writes back. The
     * value is discarded (statement). A proven int/float local is handled by
     * IntBin/FloatBin; a struct/dict MEMBER dyn inc-dec falls back.
     */
    IncDecCheckedV,

    /*
     * CHECKED subscript inc-dec `c[k]++` / `c[k]--` for a DYN/unproven base
     * (a proven flat-int array / dict goes through StoreElemInt / DictStore).
     * target = the base slot kind (0 local / 1 global / 2 capture), target2 =
     * the base slot, a = the key temp, aop = plus/minus. Mirrors
     * IncDecExpr::do_eval's dyn path: forms the element LValue via the runtime
     * Type::subscript(for_write=false) (a general array / dict has a boxed
     * element; a flat scalar element has none -> NotLValueEx, exactly as the
     * tree-walker), THROWS if it isn't int/float, then applies ±1 (int/float-
     * ONLY, so byte-identical to the dyn scalar IncDecCheckedV). The value is
     * discarded (statement). AST-FREE: its TWO error carets - the SUBSCRIPT
     * loc (a subscript-internal KeyNotFound/OOB) vs the INC-DEC loc (its own
     * NotLValue/TypeError) - come from the incdec_sites pool (`b` = the
     * index); the undefined-global-base caret from the loc side table.
     */
    IncDecElemCheckedV,

    /*
     * CHECKED MEMBER inc-dec `d.f++` / `d.f--` for a DYN/unproven base (`d.f`
     * where `d` is dyn/general holding a struct or dict). target = the base slot
     * kind (0 local / 1 global / 2 capture), target2 = the base slot, aop =
     * plus/minus. Mirrors IncDecExpr::do_eval's dyn path over MemberExpr's
     * lvalue logic: a mutable boxed STRUCT field or a DICT value is an lvalue
     * (read, check int/float, ±1); a POD field / readonly / a missing dict key
     * throws (NotLValueEx / KeyNotFoundEx), exactly as the tree-walker.
     * AST-FREE: the member key + its TWO error carets - the MEMBER loc for a
     * KeyNotFound vs the INC-DEC loc for its own NotLValue/TypeError - come
     * from the incdec_sites pool (`b` = the index).
     */
    IncDecMemberCheckedV,

    /*
     * GENERAL inc-dec over an arbitrary lvalue CHAIN, VALUE form (the R4
     * residue: `y = a[f()]++`, `z = ++d[kf()]`, `y = a[f()][g()]++`,
     * `y = a[f()].x++`, `y = mk()[0]++` - an inc-dec whose lvalue has a
     * side-effecting index/base, so the read+mutate double-compile of the
     * pure value path is unsound). The ROOT is a slot (`target2`, kind in
     * `a.lit`: 0 local / 1 global / 2 capture) or a compiled RVALUE temp
     * (kind 3 - seeding the walk with a VALUE reproduces the tree-walker's
     * rvalue-ness, so `mk()[0]++` still throws NotLValueEx); the member/
     * subscript steps + tier/flags/carets live in the `incdec_chains` pool
     * (`b` = the index; each subscript key is a pre-evaluated temp, so
     * every side effect runs EXACTLY ONCE, in source order). The walk is
     * the StoreLValueChainV intermediate walk; the FINAL step runs
     * IncDecExpr::do_eval's exact tier semantics (vm_incdec_final,
     * eval.cpp): tier 2 (a proven int/float lvalue) = the compound-store
     * `±= 1` (flat_store_core on a flat array, the byte store on a POD
     * field, else the general subscript/member lvalue + slot_rmw), postfix
     * yielding the value the store replaced; tier 3 (dyn) = the checked
     * read-modify-write (NotLValue/const/TypeError at the INC-DEC caret).
     * `target` = the dst slot (a temp for the statement form too; the
     * loader requires a frame slot), `aop` = plus/minus (inc/dec).
     */
    IncDecChainV,

    /*
     * GENERAL nested lvalue-chain store `base.step1.step2... = v` / `OP= v`
     * mixing MEMBER and SUBSCRIPT steps (`a[i].f=v`, `q.p.x=v`, `d.a[0].f=v`,
     * `s.f[i]=v`). A pure-subscript chain keeps StoreElem2V/StoreElemChainV; a
     * single `s.f`/`a[i]` keeps StoreMemberV/StoreElemValue - this is the
     * ≥2-step chain with ≥1 MEMBER step. target = value temp, target2 = base
     * slot, a.lit = base kind (0 loc/1 gbl/2 cap), a.slot = chain_steps pool
     * index, aop = the Expr14 op. Walks each intermediate step as an lvalue REF
     * (for_write=false), then stores the final step (member: vm_member_store;
     * subscript: vm_subscript_store) - byte-identical to the tree-walker's
     * chained lvalue eval. All carets use the outer lvalue loc (the loc side
     * table), matching StoreElemChainV.
     */
    StoreLValueChainV,

    /*
     * Fused compare-and-branch: if NOT (a <aop> b) then pc = target, else fall
     * through. a/b are int Operands, aop a comparison Op. One dispatch replaces
     * the tree-walker's eval_cond -> TypedScalarExpr -> Identifier chain (this
     * is what a `while (i < N)` header compiles to: jump out unless i < N).
     */
    JumpUnlessIntCmp,

    /* The FLOAT analogues of IntBin / JumpUnlessIntCmp: operands are read as
     * float (an int/bool slot promotes), the arithmetic is `double`, the result
     * is written to a float slot. div/mod (fmod) keep the zero check. For a
     * pure-float scalar loop. */
    FloatBin,
    JumpUnlessFloatCmp,

    /*
     * A typed compare producing a BOOL VALUE (not a branch): slot[target] =
     * (a <aop> b) as a real bool. The native counterpart of the boxed CmpV for
     * a comparison used as a VALUE (`x % 3 == 0` as a return/expression value -
     * M8's native typed compare otherwise exists only as the BRANCH form
     * JumpUnless{Int,Float}Cmp). a/b are int (CmpIntV) or float (CmpFloatV)
     * Operands, aop a comparison Op (lt/gt/le/ge/eq/noteq). NEVER THROWS (an
     * int/float compare can't fault) -> loc- and node-free. The float form uses
     * plain C++ compares (IEEE: a NaN operand yields false for </<=/>/>=/==,
     * true for !=), matching TypeFloat + the tree-walker.
     */
    CmpIntV,
    CmpFloatV,

    /*
     * Fused counted-loop back-edge (the register-machine superinstruction for a
     * `for`): in ONE dispatch, i += step (or -= for a descending loop), then if
     * (i <aop> bound) pc = target (loop back to the body), else fall through
     * (exit) - matching the tree-walker's raw-C ForRangeStmt counter so a `for`
     * doesn't regress. Fields: `target2` = i's slot, `b` = step, `a` = bound,
     * `aop` = the comparison Op (lt/le ascend +step, ge/gt descend -step),
     * `target` = the loop body. int-only (ForRangeStmt is always int).
     */
    ForLoopStep,

    /*
     * Native array-element read `a[i]` into a temp (Phase 5): `target2` = the
     * array's frame slot, `a` = the int index operand, `target` = the dst
     * temp slot; `node` is the Subscript (for the OutOfBoundsEx loc, and the
     * fallback below). When the slot holds a flat array it reads the element
     * directly - no Identifier/Subscript dispatch, mirroring
     * Subscript::eval_int/eval_float (negative index wraps, bounds throw). When
     * it's NOT an array (a dict / a general array), it falls back to
     * `node->eval_int` / `eval_float`. Int / float element variants.
     */
    LoadElemInt,
    LoadElemFloat,

    /*
     * Native flat-`array<bool>` element read `a[i]` into the loop var as a real
     * BOOL (the bool-foreach analogue of LoadElemInt/Float): `target2` = the
     * array slot, `a` = the int index/counter, `target` = the loop var slot.
     * Reads `flat_bools()[offset + i]` and binds `EvalValue(bool)` - so the loop
     * var is a bool, matching the tree-walker (`print(x)` -> true/false, not
     * 1/0). `i` is loop-bounded (< ArrLen), so no bounds check; the base is a
     * proven flat bool array (elem_is_bool), so no type dispatch.
     */
    LoadElemBool,

    /*
     * Array length into an int slot: slot[target] = size(slot[target2]). The
     * native-foreach loop bound over a flat array, evaluated once. `target2`
     * holds a flat array (guaranteed by ForeachStmt::elem_th), so it reads
     * SharedArrayObj::size() directly.
     */
    ArrLen,

    /*
     * String CHAR count into an int slot: slot[target] = length(slot[target2]).
     * The native `foreach (c in s)` loop bound (ForeachStmt::container_is_str),
     * evaluated once. `target2` holds a SharedStr, so it reads its view size.
     */
    StrLen,

    /*
     * Native string-CHAR read `s[i]` into the loop var: slot[target] = a 1-char
     * SharedStr of `slot[target2]`'s i-th char (`a` = the int index). The string
     * foreach analogue of LoadElemValue - a fresh 1-char string, byte-identical
     * to the tree-walker's `SharedStr(string(&view[i], 1))`. `i` is loop-bounded
     * (`< StrLen`), so no bounds check.
     */
    LoadStrChar,

    /*
     * Lever 4b - the fused `ord(s[i])`: slot[target] = the i-th BYTE of the
     * string in slot[target2] as an int (`a` = the int index operand). Runs
     * TypeStr::subscript's exact negative-wrap + bounds check (OOB caret =
     * the subscript's, via the loc side table), then reads the raw byte -
     * no 1-char SharedStr, no builtin marshal. builtin_ord's other checks
     * can't fire (the base is a PROVEN non-opt string - Subscript::base_str
     * - and a subscript result is exactly 1 char), so OOB is the op's only
     * throw.
     */
    OrdCharV,

    /*
     * Native array-VALUE-element read `a[i]` into a temp slot (Phase 5, for a
     * nested subscript `a[i][j]`): `target2` = the (general) array slot, `a` =
     * the int index, `target` = the dst temp; `node` = the Subscript. Reads the
     * i-th element VALUE (itself an array, since `a` is array<array<..>> - a
     * GENERAL array) straight from the element vector into the temp, so the
     * outer `a[i]` of a 2-D read is native; the temp is then the array slot of
     * an inner LoadElem/etc. A non-array / non-general base falls back to
     * `node->eval`. READ path only - a 2-D *write* through a temp would COW the
     * temp and not write back, so those stay fallback.
     */
    LoadElemValue,

    /*
     * Native struct-FIELD read from a flat array<PodStruct> element `pts[i].f`
     * into a scalar slot (the struct-foreach direct read): `target` = the dst,
     * `target2` = the struct-array slot, `a` = the int index/counter, `b` =
     * the field INDEX (into the def). Reads the scalar straight from the array
     * bytes at (arr.offset() + i)*stride + field.offset - NO StructObject,
     * no memcpy (what beats the tree-walker's reused-object foreach). The
     * codegen proves the base is a flat struct array + the field a non-null
     * scalar, so the read can't fault (index in range by the counted loop);
     * node-free. Int / float variants. */
    LoadStructFieldInt,
    LoadStructFieldFloat,

    /*
     * Native WHOLE-element bind from a flat array<PodStruct> `foreach (var p in
     * a)` whose body uses `p` as a value (not only scalar-field reads): `target`
     * = the loop var slot, `target2` = the struct-array slot, `a` = the int
     * index/counter. Materializes a FRESH StructObject from element i's bytes
     * (make_intrusive + memcpy) into the loop var - byte-identical to the
     * tree-walker's reused-object bind (its COW guard only ever avoids
     * overwriting a captured/stored element, which a fresh alloc trivially
     * satisfies; the values match). `i` is loop-bounded, so no bounds check;
     * node-free.
     */
    LoadStructElemV,

    /*
     * Native dict `foreach` via a LIVE map iterator (a dict has no
     * O(1) index, so it can't use the counted-loop machine). The per-loop
     * iterator STATE lives in a `vm_run_chunk`-local vector sized by
     * `Chunk::n_dict_iters`, indexed by a codegen-assigned `iter_id`.
     *
     * DictIterInit  target=iter_id, target2=dict_slot: pin the dict
     *               (intrusive_ptr copy -> alive for loop) + start the
     *               state's DictObject::Cursor.
     * DictIterNext  target=end_pc, target2=iter_id, a.slot=k, b.slot=v
     *               (-1 == `_`/unused): the cursor's next entry, or
     *               pc=end_pc; bind k, v (box-free COPIES, like
     *               LoadElemValue), fall through to the body. The cursor is
     *               what makes a body that inserts or erases keys of this
     *               dict DEFINED (#53 - it used to be a live iterator, a
     *               use-after-free) and identical to the tree-walker, which
     *               walks the same cursor. Neither op throws.
     */
    DictIterInit,
    DictIterNext,

    /*
     * Native `foreach (<ids> in [indexed] <dyn container>)`: the container's
     * static type is dyn, so the array-vs-dict choice is at RUNTIME. A live
     * iterator like DictIter, over a `Chunk::n_dyn_iters` state pool indexed by
     * `target` (a codegen-assigned iter_id). GENERAL over the id list: any
     * var count, the `indexed` form, and `_` placeholders — the per-var frame
     * slots (-1 == `_`) live in the unpack_targets pool.
     *
     * ForeachDynInit: `target` = iter_id; `target2` = the container slot;
     * `a` = nvars | (indexed << 8); `b` = the unpack_targets pool index. Pins
     * the container; if an array -> {arr, idx=0, size}; if a dict ->
     * {dict, it=begin}; else throws TypeErrorEx via the loc side table (the
     * container caret; `node` recorded by extract_locs, then nulled).
     */
    ForeachDynInit,

    /*
     * ForeachDynNext: `target2` = iter_id; `target` = end_pc. On exhaustion
     * jumps to end_pc; else binds the loop vars from the state (slots in the
     * unpack_targets entry, -1 skipped) exactly as do_iter: `indexed` binds
     * targets[0] = the iteration counter; an ARRAY element binds the single
     * remaining var BOX-FREE (arr_elem_at) or STRICT-unpacks an array element
     * into N remaining vars (the two do_iter TypeErrorEx's, carets via the
     * loc side table); a DICT binds key [, value [, none...]] (do_iter's
     * count=2 padding). Then advances.
     */
    ForeachDynNext,

    /*
     * Native STRICT foreach-unpack element: `foreach (x, y in pairs)` over a
     * proven array<array<int/float>>. The counted loop over the OUTER array is
     * the usual ArrLen/ForLoopStep; per iteration this op reads pairs[i] (a
     * general element = a flat sub-array), checks it is an array of EXACTLY N,
     * and writes its N scalars BOX-FREE into the consecutive loop-var slots.
     *   target2 = outer general-array slot, a = the index operand (loop
     *   counter, in-range), target = the first loop-var slot (x; y=tgt+1,..),
     *   b = N (loop-var count), node = the container (loc for the two strict
     *   throws - a non-array element / a length mismatch - matching do_iter,
     *   nulled by extract_locs). Int / float variants (the sub-array kind).
     */
    UnpackElemInt,
    UnpackElemFloat,

    /*
     * The GENERAL-value analogue of UnpackElemInt/Float (F-2b): the sub-array is
     * NOT flat int/float (a general / dyn / str / mixed element, e.g. shopping's
     * [str, float]), so each element binds its BOXED value (vm_arr_elem) into
     * the target slot instead of a raw scalar. Also serves the INDEXED unpack
     * `foreach (i, name, price in indexed products)` (the index var is the loop
     * counter; the unpack targets start after it). Same operands as UnpackElem*:
     *   target2 = outer array slot, a = index operand, target = first unpack
     *   slot, b = the unpack width, node = the container (strict-throw loc).
     */
    UnpackElemValue,

    /*
     * The `_`-aware / non-consecutive analogue of UnpackElemValue: instead of a
     * consecutive `target..+width` run, `target` indexes a Chunk::unpack_targets
     * per-position slot list (-1 == `_`, skipped). Handles `foreach (var a, _, b
     * in pairs)` (a `_` gets NO slot, so a/b aren't consecutive-by-position).
     * `target2` = outer array slot, `a` = index, `b` = the position count (the
     * strict length). Each element binds box-free via vm_arr_elem (flat or
     * general). node = the container (strict-throw loc).
     */
    UnpackElemTargets,

    /*
     * Native array-element store `a[i] = v` / `a[i] OP= v` (Phase 5): `target2`
     * = the array slot, `a` = the int index operand, `b` = the value operand,
     * `aop` = the store op (`Op::invalid` = plain assign, else a compound arith
     * op: a[i] = a[i] <aop> v). For a FLAT mutable int/float array it
     * stores/updates the scalar directly, mirroring the tree-walker's
     * subscript_store (bounds, negative wrap, div/mod-by-zero checked
     * BEFORE any clone like the tree-walker, COW: a slice clones, an aliased
     * non-slice clones its live slices; then invalidate the hash). A flat
     * BOOL array is handled too (P1), PLAIN-assign only (`aop == invalid`)
     * - bool has no compound - writing the value operand's 0/1 to bvec.
     * For a const/read-only / general /
     * float-in-StoreElemInt / dyn-laundered base, or a compound on a bool array,
     * it BOXES the already-computed index/value operands and dispatches through
     * the UNIVERSAL vm_subscript_store (the same shared store StoreElemValue /
     * DictStore use, mapping the base op back to its Expr14 op) - AST-FREE and
     * byte-identical to the tree-walker's flat->general path. So NO node: the
     * OOB/div0 caret comes from the loc side table (the Expr14 loc - the same
     * single loc the pre-AST-free op recorded; OOB's narrower subscript caret in
     * the tree-walker is a pre-existing single-loc limitation). Value ops are
     * emitted before the index ops so a both-throw case matches the tree-walker
     * (rhs before index). Int / float value variants (the int variant carries
     * bool arrays too; LoadElemInt reads them).
     */
    StoreElemInt,
    StoreElemFloat,

    /*
     * Native DICT element store `d[k] = v` / `d[k] OP= v` (P2): `target2` = the
     * dict's (local) slot, `a` = the KEY operand (a boxed temp slot), `b` = the
     * VALUE operand (a boxed temp slot), `aop` = the Expr14 op (`Op::assign` /
     * `addeq` / ...), `node` = the Expr14 (loc/fallback). The value is compiled
     * before the key (tree-walker order: rhs, then the lvalue's base+index; the
     * base is a side-effect-free slot read done here). vm_subscript_store uses
     * shared Type::subscript(for_write) path (auto-vivify on a plain miss,
     * COW, key-freeze) + slot_rmw, matching the tree-walker exactly. If the
     * slot doesn't hold a dict at runtime (a dyn-laundered base) it falls back
     * to `node->eval`. Emitted only when the inferencer proved base_dict.
     */
    DictStore,

    /*
     * Native STRUCT field store `s.member = v` / `s.member OP= v` (residual).
     * `target2` = the struct base's (local) slot, `a` = the member-key pool
     * index (`a.lit`, giving memUid + carets), `b` = the VALUE (a boxed temp),
     * `aop` = the Expr14 op. vm_member_store does the store (a POD field: coerce
     * + byte pod_set; a boxed field: the field LValue + slot_rmw), matching the
     * tree-walker's member_store (POD byte store / boxed field). A dict member
     * store uses DictStore instead; emitted only for a proven struct base.
     * AST-free: no `node`, carets from the member-key pool.
     */
    StoreMemberV,

    /*
     * Native GENERAL array element store `a[i] = v` / `a[i] OP= v` (P4), where
     * the element is non-scalar (array/str/struct/dyn - the StoreElem* flat
     * fast paths don't apply). `target2` = the array's (local) slot, `a` = the
     * KEY (index) operand (a boxed temp), `b` = the VALUE (a boxed temp),
     * `aop` = the Expr14 op, `node` = the Expr14. Same value-then-index compile
     * order as StoreElem; vm_subscript_store does the store via the shared
     * Type::subscript(for_write) + slot_rmw (bounds check + COW as the
     * tree-walker). A non-array runtime base falls back to `node->eval`.
     */
    StoreElemValue,

    /*
     * Native multi-assign / IdList destructure `a, b, c = <rvalue>` (F-1): the
     * rvalue is compiled into `a.slot`; `target` indexes `Chunk::unpack_targets`
     * (the target frame slots, -1 for a `_` placeholder). vm_multi_unpack does
     * the tree-walker's STRICT rule: if the rvalue is an ARRAY, its length must
     * EXACTLY match the target count (else a "cannot unpack an array of length M
     * into N variables" TypeErrorEx, loc from the side table), and each element
     * (arr_elem_boxed - box-free for a flat scalar) is written to its target;
     * a NON-array rvalue SPREADS to every target. Handles the const-literal
     * (LiteralObj), for-init, and runtime-array-value forms uniformly - the
     * array-elide fast paths (try_multi_literal_store / _scalar_spread) still
     * take the non-const LITERAL / proven-scalar cases first. AST-free.
     */
    MultiUnpackV,

    /*
     * Native NESTED general store `a[i][j] = v` / `a[i][j] OP= v` (residual): a
     * Subscript lvalue whose base is another Subscript over a slotted base.
     * `target2` = the outer base's (local) slot, `a` = KEY1 (i) temp, `b` = KEY2
     * (j) temp, `target` = the VALUE temp, `aop` = the Expr14 op. vm_nested_
     * subscript_store reads `a[i]` as a reference then stores `[j]` into it
     * (two-level vm_subscript_store; COW writes back through the inner element).
     * AST-free: caret from the loc side table (node = the outer Subscript).
     */
    StoreElem2V,

    /*
     * GENERIC N-level (>= 3) nested store `a[k0][k1]...[kn] = v` / `OP= v` - the
     * arbitrary-depth generalization of StoreElem2V (which stays the tuned 2-
     * level fast path). `target2` = the base's (local) slot, `a.lit` = the base
     * SLOT KIND (0 loc / 1 gbl / 2 cap), `a.slot` = nkeys, `b.lit` = the KEYS run
     * base (nkeys temps, BASE-to-innermost), `target` = the VALUE temp, `aop` =
     * the op. vm_subscript_chain_store walks keys[0..n-2] as reads then stores
     * keys[n-1]. AST-free: caret from the loc side table (the outer Subscript).
     */
    StoreElemChainV,

    /*
     * Typed DICT scalar READ `d[k]` / `d.k` into a temp (P3), when inference
     * proved the value is a non-null int/float. `target2` = the dict's (local)
     * slot, `target` = the dst temp; `node` = the Subscript or MemberExpr - a
     * Subscript reads its key from `a` (a boxed temp), a MemberExpr from
     * its own `memId` (interned name), keyed on `node->is_subscript`.
     * On a PRESENT key it reads the stored scalar directly via the shared
     * dict_present_value (a map find - the SAME the tree-walker uses),
     * a bool value as 0/1. On a MISSING key / non-dict base it falls back to
     * `node->eval_int` / `eval_float` (the default-dict / KeyNotFoundEx path),
     * exactly like LoadElemInt's fallback. This removes the box+unbox of the
     * generic MemberV/SubscriptV so a `s += d.a + d.b` chain is fully typed.
     */
    DictLoadInt,
    DictLoadFloat,

    /*
     * Native BUILTIN call with the VALUE ABI (no node->eval): the args are
     * already evaluated into the register run [a.lit, a.lit+b.lit); `node` =
     * the DirectBuiltinCallExpr (its baked `builtin.func_v` + its args ExprList
     * for error locs); `target` = the dst slot. Copies the arg values into a
     * buffer and calls func_v. Emitted only for a builtin that HAS func_v (a
     * migrated, read-only builtin); a mutating / AST builtin takes another
     * path (CallBuiltinLV*).
     */
    CallBuiltinV,

    /*
     * Native MUTATING-BUILTIN call (append/push/pop/insert/erase/intptr/sort/
     * reverse) with the lvalue ABI. AST-FREE: the Builtin (`func_lv`) + the
     * ArgLocs (carets + nargs) come from the `builtin_calls` pool (index in
     * `a.slot`; `a.lit` = arg0's slot KIND 0/1/2). `target` = the dst; `target2`
     * = arg0's slot; `b` (when is_lit) = a rest-run base of pre-evaluated value
     * args (REST-NATIVE - insert/erase always, a plain append/push/sort per-op),
     * unset for a no-value-arg builtin (pop/intptr). The handler forms arg0's
     * LValue* from the matching table (a not-yet-defined global -> null target ->
     * NotLValueEx, as the tree-walker) and calls func_lv, which NEVER self-evals
     * a node (append's construct-in-place is the tree-walker's append_tw + the
     * VM's EmplaceStruct). Emitted only when arg0 is a slotted identifier; a
     * subscript target is CallBuiltinLVElem.
     */
    CallBuiltinLV,

    /*
     * Emplace-append a struct (Phase 2b): `append(struct_arr, Ctor(args))` with
     * the ctor's arg VALUES already in a register run [b.lit, b.lit+nfields).
     * `a.lit` = arg0's slot KIND packed with the emplace_sites pool index
     * (`kind | idx << 2`; the kind forms the target ptr like CallBuiltinLV);
     * `target2` = arg0's slot; `target` = the dst slot. AST-FREE: the ctor's
     * POD def, the container-arg caret, and the per-field coerce carets come
     * from the emplace_sites pool; the whole-args caret (the catch) from the
     * loc side table. vm_emplace_struct coerces the values straight into
     * the flat POD-struct array's bytes (no temporary StructObject); a non-flat
     * target falls back to building the struct + a general append.
     */
    EmplaceStruct,

    /*
     * Mutating builtin with a SUBSCRIPT lvalue target (Phase 2c): append/push/
     * pop of `a[i]` / `d[k]`. `a.lit` = the BASE's slot KIND, `target2` =
     * the base's slot, `b` = the (compiled) index operand; `node` = the append
     * DirectBuiltinCallExpr (its args[0] is the Subscript, for the error loc).
     * The handler forms the base's LValue*, then the ELEMENT's LValue* via the
     * runtime `Type::subscript(base, idx, for_write=false)` - the SAME path,
     * COW) the tree-walker's Subscript::do_eval uses, given the identical base
     * LValue* - and calls func_lv, which self-evaluates its remaining args. A
     * non-lvalue element (a flat scalar / read-only) gives a null target ->
     * NotLValueEx. Emitted for append/push/pop (self-eval, not rest-native)
     * with a slotted-id base; a nested base / insert/erase decline (the
     * statement falls back whole).
     */
    CallBuiltinLVElem,

    /*
     * Mutating builtin with a struct-MEMBER lvalue target `append(s.f, x)`:
     * `a.lit` = the base's slot KIND, `target2` = the base's slot, `a.slot` =
     * the builtin_calls pool index (its `.member` is the field name, `.args` the
     * carets), `b` = the REST run base (pre-evaluated value args, rest-native).
     * The handler forms the base's LValue*, then the boxed FIELD LValue* via
     * vm_member_lvalue (the SAME check the tree-walker's MemberExpr does), and
     * calls func_lv REST-NATIVE. A POD/const/read-only/missing field -> the same
     * throw the tree-walker raises. AST-free.
     */
    CallBuiltinLVMember,

    /*
     * Native USER-function call (no node->eval): the args are already evaluated
     * into a contiguous register run [a.lit, a.lit + b.lit); `target2` = the
     * callee's GLOBAL-table slot (a DirectCallExpr with vm_direct_func, so the
     * callee is a proven user function); `target` = the dst slot for the
     * result;
     * `node` = the CallExpr (its loc is the backtrace call site + the
     * NotCallableEx loc if the slot was reassigned to a non-function). Gathers
     * the arg values and calls vm_call_func -> do_func_call, which runs the
     * callee's body via its own chunk (Phase 4) or the tree-walker. Builtins
     * (DirectBuiltinCallExpr) and struct constructors take their own ops.
     */
    CallV,

    /*
     * Like CallV but for a CachedCallExpr (a pure tree-recursive callee the
     * unroll dedups): goes through vm_cached_call, which checks the caller
     * frame's per-frame PureCache ({func, arg values} -> result) before the
     * call.
     * WITHOUT this, the exponential recursion the cache collapses (fib$0) would
     * be recomputed - a huge regression. Same operand layout as CallV.
     */
    CachedCallV,

    /*
     * Indirect call of a FUNCTION VALUE (a closure / lambda / func-valued var):
     * a plain CallExpr whose callee is Func-typed (vm_direct_func) but NOT
     * devirtualized to a global slot. The callee EXPRESSION is evaluated into
     * `target2` (a temp holding the FuncObject) before the args register run
     * [a.lit, a.lit + b.lit); the op reads it and calls vm_call_func. A
     * non-FuncObject value (dyn-laundered) throws NotCallableEx via the loc
     * table (unreachable given the Func static type). `node` = the CallExpr,
     * for the backtrace call-site loc (nulled by extract_locs).
     */
    CallValueV,

    /*
     * map()/filter() validate arg0 (the function) BEFORE evaluating arg1 (the
     * container) - a TESTED order the eager value ABI would break. So the VM
     * emits, in eval order: [compile arg0 -> t0], CheckFuncV(t0), [compile arg1
     * -> t1], MapFilterV(dst, t0, t1). CheckFuncV throws before arg1's code
     * runs, exactly like the tree-walker.
     *
     * CheckFuncV: `a` = the slot holding arg0's value; throws TypeErrorEx
     * ("Expected function") via `node` (arg0's caret) if it is not a
     * FuncObject. No dst - a pure guard.
     */
    CheckFuncV,

    /*
     * MapFilterV: `target` = dst; `a` = the (already CheckFuncV'd) function
     * slot; `b` = the container slot; `target2` bit 0 = is_filter (0 = map,
     * 1 = filter), bits 1-2 = the flat RESULT kind (map_filter_flat_hint:
     * 0 general, 1 int, 2 float, 3 bool - #97 CB3, myv v23), bit 3 the
     * filter takes its SOURCE's type (hole 1, Construct::ct_src - a
     * container seen through `dyn`; myv v49), bits 4+ the result's type
     * (Q2: a ref into Chunk::ctypes, 0 = untyped). Calls the
     * shared vm_map_filter (generic.cpp.h) - map builds a
     * fresh array, filter keeps truthy elements (array->array, dict->dict).
     * `node` = arg1 (the unsupported-container caret).
     */
    MapFilterV,

    /*
     * Native `return <expr>;` (no node->eval of the return): `a` = the slot
     * holding the already-evaluated return value (a bare `return;` loads `none`
     * into it first). Sets ctx->flow to {ret, value} and STOPS the chunk
     * (returns from vm_run_chunk), exactly as the tree-walker's return - so
     * do_func_call reads flow->value. The return EXPRESSION is compiled by
     * compile_boxed_expr, so its own calls (`return f(x)`) become CallV.
     */
    ReturnV,

    /*
     * Load an immediate into a frame slot: slot[target] = <int/float literal>
     * (`a.lit` / `a.flit`). This is the clean "move a constant to a slot" that
     * a `var i = 0` / `x = 5` compiles to (vs an `IntBin dst = imm + 0`
     * add-with-zero). Trivial, so it is NOT counted by the has_native gate (a
     * body of only constant loads isn't worth running via the VM chunk).
     */
    LoadImmInt,
    LoadImmFloat,

    /*
     * The BOXED general-value path (the zero-fallback / dyn tier). These
     * operate on EvalValue frame slots (the same slots the typed ops use, read
     * as boxed values) and call the RUNTIME directly - num_bin_op / the Type
     * vtable - so a `dyn` / string / bool scalar expr runs native instead of
     * falling back to node->eval. No Construct* (a machine-code backend lowers
     * these to runtime-library calls). Args pre-evaluated into slots.
     *
     * LoadConstV  slot[target] = consts[target2]           (a baked literal)
     * MoveV       slot[target] = RValue(slot[target2])     (alias, no clone)
     * BinOpV      slot[target] = clone(RValue(slot[a])) <aop> RValue(slot[b])
     *             via num_bin_op (arith/bitwise Op); mirrors the tree-walker
     *             (clone the left operand, then mutate it - so `a+b` doesn't
     *             corrupt a), incl. int/float promotion + string `+` concat.
     */
    LoadConstV,
    MoveV,
    BinOpV,

    /*
     * slot[target] = coerce_to_decl_type(RValue(slot[a]), int/float) - the
     * typed-store numeric coerce for a PLAIN assign to a `decl_type` i/f
     * variable. The live producer of that shape is the inferencer's
     * coerces_dyn accumulator stamp (`var s = 0; s = s + dyn` keeps `s` int
     * and the store runtime-coerces the dyn value); an EXPLICIT `int x = dyn`
     * is compile-rejected (TypeMismatchEx), so it never reaches codegen.
     * WIDENs (float <- int/bool, int <- bool), passes `none`, THROWS
     * TypeErrorEx on a non-fitting dyn runtime value (never narrows) - the
     * exact coerce_to_decl_type the tree-walker's handle_single_expr14
     * op==assign path runs. `target2` = 1 for float / 0 for int. For a LOCAL
     * lvalue this op IS the store (target = the lvalue slot); a
     * global/capture store coerces into a temp first. Caret via the loc side
     * table (the whole Expr14 span, matching the tree-walker's stamp). A
     * COMPOUND (`s += v`) does NOT coerce - handle_single_expr14 coerces
     * op==assign only - so it lowers as a plain CompoundV/StoreGlobalV.
     */
    CoerceNumV,

    /*
     * Materialize a baked const array/dict/struct literal (a LiteralObj):
     * slot[target] = eval_literal_obj(literal_objs[target2]) - an immutable
     * share or a fresh mutable deep clone. This
     * is what a `var a = [1,2,3]` / `d = {}` const-literal rvalue lowers to (a
     * scalar const is a LoadConstV; a non-const-element literal is MakeArrayV/
     * MakeDictV). Never throws (node-free).
     */
    LoadLiteralObjV,

    /*
     * Boxed compound-assign `dst OP= b` (dst = a frame slot, b a slot operand,
     * aop the BASE arith Op): copies the lvalue's value (NOT clone - so a
     * container mutates IN PLACE, matching the tree-walker's `newVal =
     * slot->get(); apply_compound_op(newVal, rhs, op)`), applies num_bin_op,
     * stores back. `node` = the statement (for the error loc). Only for a
     * dyn/string lvalue - a typed int/float compound is the IntBin/FloatBin
     * fast path.
     */
    CompoundV,

    /*
     * Boxed comparison `dst = (a <cmp> b)` -> a bool. Copies a, num_bin_op with
     * the comparison Type method (lt/gt/le/ge/eq/noteq), stores
     * EvalValue(result.is_true()) - exactly Expr06/Expr07::do_eval. `node` =
     * the right operand (error loc). A dyn/string cmp the typed path can't do.
     */
    CmpV,

    /*
     * Boxed logical `dst = a <&&|||> b` -> a bool. MyLang's `&&`/`||` do NOT
     * short-circuit at runtime (both operands always evaluate - only the
     * compile-time folder short-circuits const cases), so this is EAGER:
     * EvalValue(a.is_true() <op> b.is_true()), matching logop_loc /
     * Expr11/Expr12. `aop` = Op::land or Op::lor. No error path (is_true is
     * total).
     */
    LogV,

    /*
     * Boxed UNARY op `dst = <unaryop> a` for a dyn/general operand (the typed
     * int/float unary is the M8 TypedScalarExpr path). `a` = the operand
     * (slot/immediate), `aop` = the unary Op: `lnot` (`!` -> !is_true(), a bool),
     * `minus` (`-` -> opneg, a bool promotes to int), `bnot` (`~` -> bitwise not,
     * bool->int), `plus` (`+` -> bool->int else no-op). Mirrors Expr02::do_eval
     * (clone the operand, apply). Type errors (`-str`, `~str`) stamp the loc
     * side table. This is what an `if (!x)` / `var b = !s` over a dyn/string
     * operand lowers to (was a node->eval fallback).
     */
    UnaryV,

    /*
     * Boxed NON-LOCAL leaf loads (the boxed path's operand can be a global /
     * captured / builtin value, not only a resolved-local slot): read the value
     * into a temp `target` from `target2` = the table index. Mirror
     * Identifier::do_eval.
     *   LoadGlobalV   gfuncs->slots[target2] (throws UndefinedVariableEx via
     *                 `node` if !gfuncs->defined - a read before the decl ran)
     *   LoadCaptureV  (*captures)[target2] (a closure's per-instance capture)
     *   LoadBuiltinV  builtin_slot(target2) (an unshadowed builtin as a value)
     */
    LoadGlobalV,
    LoadCaptureV,
    LoadBuiltinV,

    /*
     * `defined(g)` where `g` is a GLOBAL-table symbol: `target` = the dst temp,
     * `target2` = the global slot. Reads `gfuncs->defined[target2]` as a bool -
     * the genuine runtime property a global's definedness is (false before its
     * decl executes, true after). AST-free (the slot is known at codegen; never
     * throws). The always-bound cases (param/local/capture/builtin) fold to
     * `true` at resolve time (try_fold_defined); this native op is what keeps
     * the ONE runtime `defined` case native (no node->eval).
     */
    DefinedGlobalV,

    /*
     * PLAIN assignment to a GLOBAL-table slot `g = <expr>` (a top-level var a
     * function reads - the write counterpart of LoadGlobalV): the value temp is
     * in `a`, `target` = the GlobalFuncTable slot index. Writes
     * gfuncs->slots[target] and marks defined[target]=1 - byte-identical to the
     * tree-walker's decl (bind + define) AND reassign (overwrite), which for a
     * plain assign are the same put(). Never throws (a typed/const/compound
     * global write takes CoerceNumV). Script-only (no SymKind::global
     * exist in the REPL), so gfuncs is never null here.
     */
    StoreGlobalV,

    /*
     * A CONST DECL of an arr/dict/func kept as a runtime symbol (`const x =
     * <LiteralObj>`). Materialize the rvalue (`a`) then BIND the slot as a
     * CONST LValue - `target` = the slot, `target2` = 0 (a main-frame LOCAL
     * slot) or 1 (a GLOBAL slot). Binding CONST (not a plain put) is what makes
     * an in-place builtin refuse it (CannotChangeConstEx); a rebind is a
     * compile error (the resolver's check_rebind).
     * Only a DECL reaches here (Expr14 with pInConstDecl); a const reassign
     * never does. Const SCALARS are inlined, so they never appear.
     */
    DeclConstV,

    /*
     * Write to a closure CAPTURE slot `cap = <expr>` / `cap OP= v` / `cap++`
     * (the write counterpart of LoadCaptureV): the value/rhs in `a`, `target`
     * = the index into the called closure's per-instance capture vector
     * (ctx->captures). `aop == Op::invalid` is a plain assign (put(RValue)),
     * else a compound / inc-dec (copy-modify-store via num_bin_op, node for the
     * caret). Unlike a global slot a capture is ALWAYS defined (snapshot at
     * closure creation), so there is no defined check. This is what a counter
     * closure's `start++` compiles to. Never emitted in the REPL (captures stay
     * map-resident there).
     */
    StoreCaptureV,

    /*
     * Boxed subscript READ `dst = base[idx]` (a general array / dict / string
     * element - the typed flat-array path is LoadElem*). `target2` = the base
     * slot, `a` = the index slot, `node` = the Subscript (error loc). Calls the
     * runtime Type::subscript(for_write=false) with an LValue* to the base slot
     * (matching Subscript::do_eval) and RValues the result into `target`.
     */
    SubscriptV,

    /*
     * Boxed member READ `dst = base.member` (a struct field / const / dict key
     * / optional-`?.`). `target2` = the base slot, `node` = the MemberExpr (its
     * memUid/memId/optional/loc). Calls the shared member_read (the value-read
     * path of MemberExpr::do_eval) into `target`.
     */
    MemberV,

    /*
     * Boxed slice READ `dst = base[start:end]` (an array / string sub-view):
     * `target2` = the base slot, `a` = the start-index slot (-1 = absent -> the
     * slice defaults to 0), `b` = the end-index slot (-1 = absent -> to the
     * end); `node` = the Slice (loc for a non-int-index TypeError, nulled by
     * extract_locs). Calls the runtime `base.get_type()->slice(base, start,
     * end)` (which RValues the base + registers the COW slice view), mirroring
     * Slice::do_eval.
     */
    SliceV,

    /*
     * Build an array VALUE from element values in a register run, into `target`
     * - the native form of a `[a, b, ..]` LITERAL whose elements aren't all
     * const (a fully-const literal is baked to a single LoadConstV, not this).
     * The N element values are in slots [a.lit, a.lit + b.lit); `target2`
     * carries the flat/general ArrHint in its low 8 bits and, above them,
     * the array's type (Q2: a ref into Chunk::ctypes, 0 = untyped). Shares
     * the tree-walker's build core (build_array_from_values). No
     * Construct*: the build never throws.
     */
    MakeArrayV,

    /*
     * Build a dict VALUE `{k0: v0, ..}` from a register run into `target` - the
     * native form of a `{..}` LITERAL. The `b.lit` key/value pairs are
     * INTERLEAVED in slots [a.lit, a.lit + 2*b.lit): key at even, value at odd
     * offset. `target2` = the dict's type (Q2: a ref into Chunk::ctypes, 0 =
     * untyped). Shares build_dict_from_pairs (freezes each key). No
     * Construct*.
     */
    MakeDictV,

    /*
     * Build a CLOSURE value `func [caps] (params) {..}` (a lambda in expression
     * position) into `target`: make_intrusive<FuncObject>(def, &ctx), which
     * snapshots the captures from ctx - byte-identical to FuncDeclStmt::do_eval
     * for a lambda (id == null). `target2` = the index into Chunk::closure_defs
     * (the program-lifetime FuncDeclStmt*; the closure inherently needs its
     * definition, but the Instr carries only an index, no raw Construct*). The
     * ctor never throws for a resolved closure (captures are all resolved), so
     * node-free / no loc. This is what a `return <lambda>` / `var f = <lambda>`
     * folds to.
     */
    MakeClosureV,

    /*
     * Construct a POD struct STANDALONE `P(x, y)` into `target`: the field arg
     * values are in the register run [a.lit, a.lit + b.lit), `target2` = the
     * index into Chunk::struct_defs (the program-lifetime StructTypeDef*; the
     * Instr holds only the index). vm_struct_ctor coerces the values into
     * the POD bytes. The codegen emits this ONLY when nargs ==
     * nfields and every arg is a typed scalar (th==i/f) the inferencer proved
     * assignable, so coerce cannot throw; a defensive throw is caught + given
     * the construction's loc (loc side table). The append-fused ctor is
     * EmplaceStruct, not this.
     */
    StructCtorV,

    /*
     * Construct a BOXED (non-POD) struct `B(a, x)` into `target`: the field arg
     * values are in the register run at [a.lit, a.lit + nargs), where nargs =
     * boxed_ctors[target2].arg_locs.size(); `target2` = the index into
     * Chunk::boxed_ctors (the StructTypeDef* + per-arg carets). Unlike the POD
     * ctor, a boxed field's coerce CAN throw (a dyn-laundered wrong value), so
     * the per-arg carets are pooled (serializable, no `node`) and the throw
     * reports the offending arg's caret - byte-identical to the tree-walker's
     * construct_struct. Omitted trailing opt fields (nargs < nfields) bind none.
     */
    StructCtorBoxedV,

    /*
     * Unconditionally THROW a runtime error whose kind/loc/name are pooled in
     * Chunk::throws[target] (a serializable `{ThrowKind, Loc, name}`). This is
     * the native form of an always-throwing construct the tree-walker runs and
     * throws on — an undefined name in an rvalue/callee position, an assignment
     * to a non-lvalue (a literal) or a builtin, an lvalue-builtin on a literal
     * arg0. The codegen emits it (after compiling any side-effecting rvalue) in
     * place of a tree-walked fallback, so the same exception fires at the same
     * point with the byte-identical caret — AST-free.
     */
    ThrowRuntimeV,

    /*
     * Generic INDIRECT call of a `dyn` callee — AST-FREE (F1 step 2).
     * `target` = dst; `target2` = the callee temp; `a` = the arg-run base;
     * `b` = nargs | (call_sites pool idx << 12). The CallSite entry carries
     * the ArgLocs data (whole-args caret + per-arg carets + arr_hint) AND
     * arg0's LVALUE DESCRIPTOR — the by-ref encoding: frame slots can't hold
     * an LValue*-boxed value (LValue::type_checks), so instead of
     * materializing the tree-walker's raw arg value, the op RE-DERIVES
     * arg0's LValue* at dispatch, only when the callee turns out func_lv
     * (the CallBuiltinLV/LVElem/LVMember model). Args 1..n-1 are
     * pre-evaluated into the run; arg0's VALUE fill depends on its form —
     * elem/member fill run[0] via the ordinary SubscriptV/MemberV (throws at
     * arg0's position, the tree-walker's order; the elem INDEX rides a
     * RESERVED temp the descriptor re-reads), slot/undef leave run[0] for
     * the dispatch to derive (an undefined global/unresolved name surfaces
     * at the CONSUMER — bind/adapter — like the tree-walker's raw
     * UndefinedId). Dispatch: FuncObject → vm_call_func (run[0] filled with
     * the derived RValue first); struct → construct_struct_v; Builtin →
     * dispatch_builtin_values by Kind (value / lvalue / EAGER map-filter /
     * lazy tripwire) — the same shared code the tree-walker's indirect
     * branch calls, so both engines agree. A CheckCallableV precedes the
     * arg run (a non-callable callee throws BEFORE the args evaluate). The
     * call-site loc rides the loc side table (do_func_call backtraces).
     */
    CallValueGenericV,

    /*
     * Throw NotCallableEx (callee caret via the loc side table) unless the
     * value in slot `a` is callable — a FuncObject, a Builtin, or a struct
     * type descriptor. Emitted between an indirect call's callee and its arg
     * run: the tree-walker's dispatch throws NotCallableEx BEFORE any arg
     * evaluates, and the eager arg run would otherwise reorder that. (The
     * earlier FuncObject-only CheckCallableV was reverted for rejecting
     * builtin callees; this one admits all three callable kinds.)
     */
    CheckCallableV,


    /*
     * Build a FLAT array<PodStruct> LITERAL `[P(a,b), P(c,d), ..]` into `target`
     * in ONE op - the FUSED form of N StructCtorV + MakeArrayV (F-4). The N
     * structs' field args are compiled INTERLEAVED into the register run
     * [a.lit, a.lit + N*M) (struct i's field j at base + i*M + j, M =
     * def->fields.size()); `b.lit` = N; `target2` = the Chunk::struct_defs index.
     * vm_make_struct_array coerces the values STRAIGHT into a contiguous flat
     * byte buffer (no intermediate StructObject per element, unlike the
     * StructCtorV path) and builds the flat mode-5 array - so it BEATS the
     * tree-walker's LiteralArray::do_eval (which allocates N StructObjects then
     * packs them). Emitted only when every element is a same-POD-struct ctor
     * with all-scalar field args (coerce can't throw); a defensive throw is
     * stamped with the ctor loc (loc side table). This is the EmplaceStruct
     * pattern for a whole literal.
     */
    MakeStructArrayV,

    /*
     * Branch on a BOXED bool slot: if NOT slot[target2].is_true(), pc = target.
     * A boxed condition (`if (a == b)`, `while (x != none)`, `if (x)`) compiles
     * to <boxed expr into a slot> + this. Mirrors the tree-walker's is_true()
     * truthiness (0/none/[]/{} false).
     */
    JumpUnlessTrueV,

    /*
     * Null-coalescing short-circuit: if slot[a] is NOT none, pc = target.
     * `a ?? b` compiles to <lhs into dst> + this (skip the rhs) + <rhs into
     * dst> - CoalesceExpr::do_eval's exact semantics (the rhs is never
     * evaluated for a non-none lhs). A pure none test - never throws, so it
     * is node/loc-free.
     */
    JumpIfNotNoneV,

    /*
     * VM exceptions (P8 Inc 0). A `try/catch` (no finally) lowers to a handler
     * region; `throw` + runtime errors still go through the C++ boundary in
     * vm_run_chunk, which routes them into the handler stack. All AST-free
     * (offsets + pool indices), so serializable.
     *   PushHandler(a=region id): push an active try region. The region
     *            names its Chunk::handler_sites entry - the clause list the
     *            RAISE PATH matches against (#78 step D; there is no
     *            interpreted matcher chain any more) - and its per-frame
     *            {exc, pend} slot.
     *   PopHandler: pop it (the try body exited normally).
     *   Rethrow: `rethrow` in a catch body → re-raise vm_exc with the
     *            rethrow-site loc (from the loc side table).
     *   Throw(a=value slot): raise the value (Inc 1). A same-frame catch is a
     *            NATIVE jump (no C++ throw); no handler here → C++ throw
     *            (cross-frame). The throw-site loc is in the loc side table.
     *   SetPend(target=Pend): set the pending action the SHARED `finally` must
     *            resume - normal or reraise (Inc 2b). A flow op inlines its own
     *            finally (Inc 2c), so it never sets a pending action.
     *   EndFinally: at the shared `finally` block's end, resume vm_pend - fall
     *            through (normal) or re-raise vm_exc (reraise).
     */
    Throw,
    PushHandler,
    PopHandler,
    Rethrow,
    SetPend,
    EndFinally,

    /* Stop the program. */
    Halt,

    /*
     * B1/B2 SPECIALIZED ARITHMETIC (plans/archived/vm-performance-roadmap.md): the
     * per-operator, per-operand-shape variants of IntBin/FloatBin, selected
     * by specialize_arith_ops (codegen.cpp) as an in-place post-codegen
     * rewrite. Each removes IntBin's inner 11-way `aop` switch (a second
     * data-dependent indirect branch per arith op) AND the two `is_lit`
     * operand-decode branches - a tight 3-address handler under the
     * computed-goto dispatch. RR = both operands slots; RI = b is an
     * immediate (a lit-first COMMUTATIVE op is operand-swapped into RI at
     * specialize time; lit-first non-commutative stays IntBin). Div stays
     * IntBin (zero check + rare); IntModRI is selected only for a NONZERO
     * immediate (the `s % 1000000007` checksum shape - no zero check
     * needed); shifts call bit_shl/bit_shr for the exact count semantics.
     * FloatBin keeps div (and any bool-literal oddity); float `+`/`*`
     * operand-swap is exact for IEEE values (NaN payloads are not
     * observable in-language).
     */
    IntAddRR, IntAddRI, IntSubRR, IntSubRI, IntMulRR, IntMulRI,
    IntAndRR, IntAndRI, IntOrRR, IntOrRI, IntXorRR, IntXorRI,
    IntShlRR, IntShlRI, IntShrRR, IntShrRI,
    IntModRI,
    FloatAddRR, FloatAddRI, FloatSubRR, FloatSubRI, FloatMulRR, FloatMulRI,

    /*
     * D1 (plans/archived/vm-performance-roadmap.md): the dedicated `append(a, x)` /
     * `push(a, x)` op - the CallBuiltinLV shape (a.slot = builtin_calls pool
     * idx, a.lit = arg0's slot KIND, target2 = arg0's slot, b.lit = the
     * value's slot, target = the result dst) with the marshaling deleted:
     * arr_append_fast appends a fitting element straight into the array
     * (flat or general, hash maintained); any other shape (const/readonly/
     * slice/non-array/flat mismatch/undefined global) falls back to the
     * FULL builtin path with the pooled carets - byte-identical errors.
     */
    AppendV,

    /*
     * F1 (plans/archived/vm-performance-roadmap.md): a TYPED math-builtin call -
     * `sqrt(x)`/`sin(x)`/`log(x)`/`float(x)`/`abs(float)`/`pow(x,y)` with a
     * float-proven result and float-compilable arg(s). Reads the operand(s)
     * RAW (read_float_operand - an int operand promotes), calls the C
     * function, writes the raw double via write_float_slot - the whole
     * CallBuiltinV marshal (arg moves into the run, the buffer copy, the
     * ArgLocs, the builtin fn-pointer call, the boxed result store) is
     * deleted. NEVER THROWS: the 1/2-arg float builtins have no domain
     * checks (libm NaN/inf semantics) and their only errors - arity,
     * non-numeric arg - are excluded at compile time (arity gated at
     * selection; the arg PROVEN numeric by inference, tag-checked under
     * VM_HARDENING like every float operand). So the op is loc- AND
     * node-free. Layout: target = dst, target2 = the MathFn selector,
     * a = x, b = y (2-arg only). Selected by try_math_fn (codegen.cpp)
     * ahead of the generic CallBuiltinV lowering.
     */
    MathFnV,

    /*
     * H1 (plans/archived/vm-performance-roadmap.md): the TYPED standalone struct-member
     * READ `p.x` (th==i / th==f, a proven non-opt struct base in a LOCAL slot)
     * - the standalone twin of the flat-array LoadStructField* pair, and the
     * VM analog of the tree-walker's M8 MemberExpr::eval_int/eval_float. The
     * fast path reads a POD field's scalar STRAIGHT from the instance's bytes
     * (slot_of + a raw load - no boxed temp, so the consuming arith stays
     * IntBin/FloatBin instead of a member.v + bin.v boxed chain); any other
     * shape (a boxed struct's field, a dict base, a const member) falls to
     * the shared member_read_core + the write_scalar_slot promotion/type-
     * check, byte-identical to the tree-walker's Construct::eval_int/float
     * fallback. Layout: target = dst, target2 = the base slot, a.lit = the
     * member_keys pool index (uid + carets). AST-free.
     */
    LoadMemberInt, LoadMemberFloat,

    /*
     * E4 FUSIONS (plans/archived/vm-peephole.md) - adjacent-pair superinstructions the
     * peephole's fusion rules synthesize, CHOSEN FROM THE DYNAMIC PAIR
     * PROFILE (760M dispatches over the bench suite; each rule requires the
     * intermediate temp DEAD - the existing liveness - and no branch target
     * on the second op):
     *
     * IntAddModRI - `IntAdd{RR,RI} t = a + b; IntModRI dst = t % imm` (3.4%
     * of all dispatches: the checksum shape `s = (s + x) % M`) fuses to
     * `dst = (a + b) % imm`. NEVER THROWS (the ModRI imm is nonzero by
     * selection; the add wraps) - loc/node-free. The int32 imm rides in
     * `target2` (gated on fitting; 1e9+7 does), operands in a/b.
     *
     * JumpUnlessElemInt - `LoadElemInt t = arr[i]; JumpUnlessTrueV t, L`
     * (1.7%: the sieve test `if (a[i]) ...`) fuses to "load + test + branch"
     * in one dispatch. Keeps the LOAD's node/loc (the OOB caret) - the
     * fused op is written over the load in place, so node_idx rides along.
     * target = L, target2 = the array base slot, a = the index operand.
     */
    IntAddModRI, JumpUnlessElemInt,

    /*
     * The #9 RESIDUAL FUSION BATCH (roadmap; same pair-profile method):
     *
     * IntAddStep - `IntBin(+) s = s + x; ForLoopStep(step imm 1)` (the
     * accumulate-then-step loop tail) in one dispatch. Gated on the
     * accumulator shape (add dst == add a, both slots) and the i++/i--
     * step. NEVER THROWS (the add wraps; the step never throws) -
     * loc/node-free. Encoding: `target` = the loop pc, `target2` = the
     * counter slot, `aop` = the compare, a_dual = (add dst, BOUND: an
     * int32 imm when a_is_lit else a slot - this op's private use of the
     * a-lit bit alongside the dual view), b = the add's rhs operand.
     *
     * ForStepElemInt - `ForLoopStep(step imm 1)` whose branch target is a
     * `LoadElemInt` indexed BY THE COUNTER (the `for i: ... a[i]` back
     * edge): on a taken back edge the element load runs in the SAME
     * dispatch and control lands PAST the original load (target = load pc
     * + 1); the original load stays in place for the loop-entry path. The
     * load's OOB caret rides along (this op's loc = the load's node, like
     * JumpUnlessElemInt). Encoding: `target2` = counter, `aop` = compare,
     * a = the bound operand (as ForLoopStep), b_dual = (array slot, elem
     * dst slot).
     *
     * StructFieldAddInt - `LoadStructFieldInt t = a[i].f; IntBin(+)
     * dst = other + t` (bench 65's reduction - the adds chain through
     * temps, so this is GENERAL 3-address, the accumulator being the
     * special case) fuses to `dst = other + a[i].f` when t is a dead-
     * after temp. The field read is proven no-fault (the struct-foreach
     * guarantee) and the add wraps - loc/node-free. Encoding: `target` =
     * the add's dst, `target2` = the struct-array slot, a = the index
     * operand, b_dual = (field index, the other add operand's slot).
     */
    IntAddStep, ForStepElemInt, StructFieldAddInt,

    /*
     * Native-AOT (plans/archived/native-aot.md): enter a compiled x86-64 fragment.
     * `a` (int lit) = the byte offset of the fragment entry inside
     * Chunk::native. The fragment (a frameless leaf: slots base in, resume
     * pc out, caller-saved regs only) runs a whole straight-line RUN of
     * proven-scalar ops - or bails early - and returns the pc where the
     * interpreter resumes. Inserted by jit_compile_chunk AFTER all other
     * passes (the peephole/liveness/ref_slots never see it); the run's
     * ORIGINAL ops stay in place, so any bail pc resumes interpreted.
     * Never emitted on unsupported platforms or when the JIT is off.
     */
    EnterNative,

    /*
     * model-flip M2 (plans/archived/model-flip.md): the ISLAND fall-through terminator.
     * In the "native containers with bytecode islands" model, a native
     * container `call`s vm_exec_block(from_pc) to run an interpreted island;
     * the island ends with an ExitBlock, whose handler hands control back to
     * the container (returns from vm_dispatch) with the resume pc in `a_lit`
     * (where the container continues - the next block). ONLY reached via
     * vm_exec_block; not emitted by codegen yet (M3 wires the emitter). Its
     * `a_lit` IS a pc field (add to visit_pc_fields when M3 emits it).
     */
    ExitBlock,

    /*
     * The NESTED-READ FUSION (plans/archived/unboxing.md option A): `dst =
     * base[i][j]` in ONE op, the read-side twin of StoreElem2V. Without it
     * the pair is `LoadElemValue t = base[i]` then `LoadElemInt dst = t[j]`
     * - and materialising `t` costs a helper call, an intrusive_ptr retain,
     * a 32-byte EvalValue copy, a live-slices registration and a release
     * next iteration, for a row that is ALIVE FOR EXACTLY ONE INSTRUCTION.
     * The fused op BORROWS the row instead: a raw `const EvalValue &` into
     * the outer array's storage that never leaves the op.
     *
     * Sound because nothing can run in between: the borrow is taken and
     * consumed inside one instruction (no user code, no allocation, no
     * mutation, no unwinding), the OUTER array holds the row's reference
     * throughout, the op only READS so it can trigger no copy-on-write
     * detach, and it creates no VIEW so there is nothing to register in the
     * parent's live-slices set.
     *
     * `target` = dst slot, `target2` = the base array slot, `a` DUAL =
     * (the outer index SLOT, the chain_locs pool idx), `b` = the inner
     * index operand (slot or int literal). The two levels need DIFFERENT
     * carets - an OOB on `i` must report the `base[i]` span and one on `j`
     * the whole `base[i][j]` span - which one loc-table entry per pc cannot
     * hold, so the pair comes from `chain_locs` exactly as the store side's
     * per-step carets do. That is also why the outer index is restricted to
     * a slot: the dual spends `a`'s payload. Any other shape (a literal
     * outer index, a non-array level, a dict) simply keeps the unfused
     * pair, byte-identically.
     */
    LoadElem2Int,
    LoadElem2Float,

    /*
     * #53 option 1 - THE FOREACH SHIFT GUARD. A foreach over an array
     * raises OutOfBoundsEx (at the container) at its next step when its
     * body MOVED elements of the array it walks - pop, erase, an insert
     * that is not at the end (SharedObject::shift_epoch, bumped by each).
     *
     * ArrEpochMark  `target` = an int slot m, `target2` = the loop's
     *               container temp c: m = c's fe_mark() - the storage's
     *               shift epoch, or -1 for a SLICE view (which can never
     *               shift) or a non-array (an image's corrupt operand).
     *               Emitted once, after the loop's ArrLen. Never throws.
     * ArrEpochCheck `target2` = c, `a` = the slot m (ALWAYS a slot - the
     *               JIT reads it from memory; verify_chunk refuses a
     *               literal): raise OutOfBoundsEx if c.fe_shifted(m). The
     *               caret is the container (loc side table). Emitted at
     *               the top of each iteration BEFORE the element load, so
     *               a moved element can never be bound first (an unpack's
     *               length error would otherwise beat the raise).
     *
     * Neither is emitted when struct_fe_body_inert(..., shift_only) PROVES
     * the body cannot move an element (no user call, no pop / erase /
     * insert) - every foreach bench body - so the guard costs nothing
     * there. The tree-walker and the dyn foreach (DynIterState::mark)
     * test the same epoch in C++.
     */
    ArrEpochMark,
    ArrEpochCheck,

    /*
     * #97 CLOSURE INLINING (plans/closure-inlining.md) - the inline cache
     * the bytecode splice builds at a CallValueV site whose callee set the
     * callee-set analysis names as ONE function:
     *
     *     GuardCalleeV     fn, closure_defs[D] -> else Lcall
     *     <D's body, re-based; its capture ops read THROUGH fn>
     *     Jump             Ljoin
     *   Lcall:
     *     CallValueV       (the original op)
     *   Ljoin:
     *
     * GuardCalleeV     `a` = the callee SLOT (always a slot), `target2` =
     *                  a closure_defs index, `target` = the else-pc. Falls
     *                  through iff the slot holds a FuncObject whose
     *                  `func` IS closure_defs[target2]; otherwise jumps.
     *                  Reads, never writes, never throws. The guard is
     *                  kept even though the analysis proves it true: on a
     *                  loaded image the callee set is INPUT, and the miss
     *                  arm is the original call, so a wrong table costs
     *                  speed, never an answer.
     * LoadCaptureOfV   LoadCaptureV with an EXPLICIT closure: `target` =
     *                  the dst slot, `target2` = the capture index, `a` =
     *                  the slot holding the FuncObject (always a slot;
     *                  the guard above proved it one, of the right def).
     * StoreCaptureOfV  a PLAIN StoreCaptureV with an explicit closure:
     *                  `a` = the value slot, `target` = the capture index,
     *                  `b` = the FuncObject's slot. No compound form (the
     *                  splice declines a compound capture store).
     *
     * Only the splice emits these; codegen proper never does. `cap_scalar`
     * (0x40) carries over from the op each one replaces.
     */
    GuardCalleeV,
    LoadCaptureOfV,
    StoreCaptureOfV,

    /*
     * THE STRICT-UNPACK LENGTH TEST of a destructure whose rvalue the
     * inferencer PROVED an array - a multi-assign `a, b, c = arr`
     * (Expr14::unpack_rv_array) or a foreach unpack's row.
     *   `target2` = the array's slot (always a slot);
     *   `a`       = a literal N, the target count (`_` included);
     *   `b`       = literal flags: bit 0 the FOREACH message (its
     *               "foreach: " prefix), bit 1 / bit 2 = the rvalue is
     *               PROVEN array<int> / array<float>;
     *   `target`  = a flag slot, or -1 - with bit 1 or 2 set it receives
     *               int 1 when the array's storage IS that flat kind, else
     *               0.
     * Raises the destructure's TypeErrorEx - "cannot unpack an array of
     * length M into N variables", caret = the loc side table (the Expr14,
     * or the foreach's container) - unless the array holds exactly N
     * elements. The codegen follows it with one element read per target:
     * LoadElemInt/Float on the flag, else LoadElemValue - which binds each
     * element's ACTUAL value, as the ops this replaces (MultiUnpackV,
     * UnpackElem*) always did: an array<float> built in an unhinted
     * position can hold an int, and a typed read of it raises. Unlike
     * those ops (pool-target ops, barriers to every dataflow table) it has
     * an exact use/def row. A non-array base (an image's corrupt operand)
     * raises nothing and flags 0; the reads keep their own checks.
     */
    UnpackLenCheck,

    /*
     * RULE 1 (2026-10-05): refuse `none` bound to a parameter not declared
     * `opt` - and, since #49, a value that does not fit a parameter's
     * declared type (ParamDesc::fit) - emitted IMMEDIATELY BEFORE a user
     * call (CallV / CachedCallV / CallValueV) whose arguments the
     * inferencer could not prove safe (CallExpr::check_args(): the
     * none_arg_mask - a `dyn` is non-opt by type and may still hold none -
     * or fit_args, a `dyn` value bound to a typed parameter). `target` =
     * the callee's kind (0 = the frame slot
     * `target2` holds the callee VALUE, a CallValueV's; 1 = the global
     * slot `target2`, a CallV's), `a` = the argument run's base, `b` = its
     * count - the call's own operands. If the callee is a function,
     * bind_fault walks the arguments in parameter order and the op
     * raises the TypeErrorEx the bind would - after every argument
     * evaluated, before any callee frame, at the same argument
     * (Exception::bind_arg selects the op's arg_locs caret; base_locs
     * holds the argument list). Anything
     * else - a non-function, an unbound global - passes: the call raises
     * its own error. A separate op, not a check inside the call, so every
     * native call tier and the bytecode inliner stay as they are: the call
     * never sees a none, and the inliner pastes its body after this op
     * (it does not paste a body that holds one).
     * Standing between the run and the call, it also stops the staging
     * scans (argument fusion, the inliner's step 1) - safely, as both
     * only fuse adjacent moves.
     */
    CheckNoneArgsV,

    /*
     * BOXES (plans/class-and-box.md, step 3) - `*b`, the value a box
     * holds, shared by every engine through box_load_want / box_store
     * (eval.cpp).
     *
     * LoadBoxV   slot[target] = *slot[a]: the box's value (a COPY of a
     *            box<P>'s struct). `b` (an int literal) = the box the
     *            inferencer proved (DerefExpr::want: 0 any, 1 int, 2 float,
     *            3 bool, 4 str, 5 a struct); for 5, `target2` = the
     *            Chunk::struct_defs index of the struct, else -1. A value
     *            that is not a box, or a box of another element, raises a
     *            TypeErrorEx - caret: the loc side table (the `*b`).
     * StoreBoxV  *slot[a] = slot[b]: box_store - an int into a box<float>
     *            widens, a misfit or a read-only box raises (caret: the
     *            `*b`); a box<P> takes the struct's fields in place,
     *            keeping its identity. Writes no frame slot.
     *
     * `*b OP= v` and `(*b)++` lower to LoadBoxV, the operator (CompoundV
     * / IncDecCheckedV on the temp) and StoreBoxV, the box held in one
     * slot; the rvalue of a store is evaluated before the box.
     */
    LoadBoxV,
    StoreBoxV,

    /*
     * #49: CheckFitV - a value a store, or an in-place builtin, is about
     * to put into a place whose type is fixed: slot[a] is checked against
     * Chunk::fit_specs[target2] (value_fits) and a misfit raises a
     * TypeErrorEx naming the place (fit_error) - caret: the loc side table
     * (the value's span). Emitted after the value's numeric widening and
     * before the store, only where the inferencer saw the value may misfit
     * (Expr14::rv_fit, Subscript::key_fit, ExprList::arg_fit). Writes no
     * frame slot. The bytecode inliner pastes no body that holds one.
     */
    CheckFitV,

    /*
     * Q2: StampTypeV - the array in slot[a], a fresh `a + b` the BinOpV
     * just built (its copy of `a` starts untyped, ctype_sum_copy), gets
     * the sum's static type: Chunk::ctypes[target2 - 1] (target2 >= 1, a
     * ctype_ref). Never throws, writes no frame slot; emitted right after
     * such a BinOpV only. The bytecode inliner pastes no body that holds
     * one (its ref names the callee's pool).
     */
    StampTypeV,

    /*
     * CastV - `cast<T>(x)` (plans/cast.md): slot[target] = cast_value(
     * slot[a], Chunk::cast_types[target2]) - the conversion every engine
     * shares (types/cast.cpp.h). A refusal raises InvalidValueEx (a value
     * the conversion cannot take) or TypeErrorEx (a value of the wrong
     * kind) - caret: the loc side table (the cast's argument). The dst may
     * hold a reference (a container, an instance, a `dyn` value). The
     * bytecode inliner pastes no body that holds one (its index names the
     * callee's pool).
     */
    CastV,

    /*
     * Rule 8.2: InstanceSelectV - slot[target] = the callee value in
     * slot[a], viewed with a closure template instance's body when it is
     * that template's closure object: Chunk::closure_defs[target2] is the
     * BASE's descriptor, closure_defs[b] (a literal index) the instance's.
     * A FuncObject whose descriptor is the base becomes an instance view
     * (FuncObject::InstanceView: the instance's body, the object's own
     * capture slots); any other value is copied as it is. Emitted right
     * after a value call's callee, at a site an instance serves
     * (CallExpr::inst_desc); the call then calls slot[target]. Raises
     * only OutOfMemoryEx (caret: the call, from the loc side table). The
     * dst holds a reference. The bytecode inliner pastes no body that
     * holds one (its indices name the callee's pool).
     */
    InstanceSelectV,

    /*
     * SENTINEL - the opcode count, never emitted or executed. Backs the
     * computed-goto dispatch table's size/order static checks (see
     * ML_FOR_EACH_OPCODE below and vm.cpp's vm_optbl); disasm handles it
     * with an unreachable case so its -Wswitch exhaustiveness stays intact.
     */
    OpCount_,
};

/*
 * Every opcode, IN ENUM ORDER - the single generation point for the
 * computed-goto dispatch table (vm.cpp builds `vm_optbl` from it, one
 * `&&lbl_<Op>` per entry). KEEP IN EXACT ENUM ORDER when adding an op:
 * `ml_opcode_list_in_order()` below static-asserts every listed name sits
 * at its own enum index and that the list covers the whole enum (OpCount_),
 * so a missing, extra, or misplaced entry is a COMPILE error, never a
 * silently mis-dispatching table.
 */
#define ML_FOR_EACH_OPCODE(X) \
    X(Jump) X(IntBin) X(IncDecCheckedV) X(IncDecElemCheckedV) \
    X(IncDecMemberCheckedV) X(IncDecChainV) \
    X(StoreLValueChainV) X(JumpUnlessIntCmp) X(FloatBin) \
    X(JumpUnlessFloatCmp) X(CmpIntV) X(CmpFloatV) \
    X(ForLoopStep) X(LoadElemInt) X(LoadElemFloat) \
    X(LoadElemBool) X(ArrLen) X(StrLen) X(LoadStrChar) X(OrdCharV) X(LoadElemValue) \
    X(LoadStructFieldInt) X(LoadStructFieldFloat) X(LoadStructElemV) \
    X(DictIterInit) X(DictIterNext) X(ForeachDynInit) X(ForeachDynNext) \
    X(UnpackElemInt) X(UnpackElemFloat) X(UnpackElemValue) \
    X(UnpackElemTargets) X(StoreElemInt) X(StoreElemFloat) X(DictStore) \
    X(StoreMemberV) X(StoreElemValue) X(MultiUnpackV) X(StoreElem2V) \
    X(StoreElemChainV) X(DictLoadInt) X(DictLoadFloat) X(CallBuiltinV) \
    X(CallBuiltinLV) X(EmplaceStruct) X(CallBuiltinLVElem) \
    X(CallBuiltinLVMember) X(CallV) X(CachedCallV) X(CallValueV) \
    X(CheckFuncV) X(MapFilterV) X(ReturnV) X(LoadImmInt) X(LoadImmFloat) \
    X(LoadConstV) X(MoveV) X(BinOpV) X(CoerceNumV) X(LoadLiteralObjV) \
    X(CompoundV) X(CmpV) X(LogV) X(UnaryV) X(LoadGlobalV) X(LoadCaptureV) \
    X(LoadBuiltinV) X(DefinedGlobalV) X(StoreGlobalV) X(DeclConstV) \
    X(StoreCaptureV) X(SubscriptV) X(MemberV) X(SliceV) X(MakeArrayV) \
    X(MakeDictV) X(MakeClosureV) X(StructCtorV) X(StructCtorBoxedV) \
    X(ThrowRuntimeV) X(CallValueGenericV) X(CheckCallableV) \
    X(MakeStructArrayV) X(JumpUnlessTrueV) X(JumpIfNotNoneV) X(Throw) \
    X(PushHandler) X(PopHandler) X(Rethrow) \
    X(SetPend) X(EndFinally) X(Halt) \
    X(IntAddRR) X(IntAddRI) X(IntSubRR) X(IntSubRI) X(IntMulRR) \
    X(IntMulRI) X(IntAndRR) X(IntAndRI) X(IntOrRR) X(IntOrRI) \
    X(IntXorRR) X(IntXorRI) X(IntShlRR) X(IntShlRI) X(IntShrRR) \
    X(IntShrRI) X(IntModRI) X(FloatAddRR) X(FloatAddRI) X(FloatSubRR) \
    X(FloatSubRI) X(FloatMulRR) X(FloatMulRI) X(AppendV) X(MathFnV) \
    X(LoadMemberInt) X(LoadMemberFloat) X(IntAddModRI) X(JumpUnlessElemInt) \
    X(IntAddStep) X(ForStepElemInt) X(StructFieldAddInt) X(EnterNative) \
    X(ExitBlock) X(LoadElem2Int) X(LoadElem2Float) X(ArrEpochMark) \
    X(ArrEpochCheck) X(GuardCalleeV) X(LoadCaptureOfV) X(StoreCaptureOfV) \
    X(UnpackLenCheck) X(CheckNoneArgsV) X(LoadBoxV) X(StoreBoxV) \
    X(CheckFitV) X(StampTypeV) X(CastV) X(InstanceSelectV)

/*
 * MathFnV's function selector (Instr::target2). The names match the builtin
 * names (tofloat_ is the numeric `float(x)` conversion; fabs_ is `abs` on a
 * float-proven operand). All are float(float[,float]) with NO domain throw -
 * a new entry must keep that contract (MathFnV is loc/node-free).
 */
enum class MathFn : int {
    sqrt_, cbrt_, sin_, cos_, tan_, asin_, acos_, atan_,
    exp_, exp2_, log_, log2_, log10_, ceil_, floor_, trunc_,
    tofloat_, fabs_,
    pow_,   /* the only 2-arg entry (Instr::b = y) */
};

namespace ml_opcheck {
#define ML_OPCODE_ENUMV(N) OpCode::N,
constexpr OpCode ml_op_order[] = { ML_FOR_EACH_OPCODE(ML_OPCODE_ENUMV) };
#undef ML_OPCODE_ENUMV
constexpr bool ml_opcode_list_in_order()
{
    constexpr size_t n = sizeof(ml_op_order) / sizeof(ml_op_order[0]);
    if (n != static_cast<size_t>(OpCode::OpCount_))
        return false;
    for (size_t i = 0; i < n; i++)
        if (static_cast<size_t>(ml_op_order[i]) != i)
            return false;
    return true;
}
static_assert(ml_opcode_list_in_order(),
              "ML_FOR_EACH_OPCODE is out of sync with enum OpCode - keep the "
              "list in EXACT enum order (see the comment above it)");
}   /* namespace ml_opcheck */


/*
 * A register-machine operand: a resolved-local frame SLOT (the VM's registers
 * are the frame slots) or an immediate int literal. Read by the native int ops.
 */
struct Operand {
    bool is_lit = false;
    /* When is_lit, which immediate kind is live: an int op (IntBin) always
     * reads `lit`, a float op (FloatBin) `flit`, so for those it is implied; a
     * BOXED
     * op (BinOpV/CmpV/LogV/CompoundV) reads whichever this says and
     * materializes an EvalValue of that kind - so `r0 - 3`, `f + 1.5`,
     * `b && true` need no LoadConstV first. `b` (bool) stores 0/1 in `lit`. */
    enum class LitKind : unsigned char { i, f, b };
    LitKind lit_kind = LitKind::i;
    int slot = -1;         /* frame slot index when !is_lit */
    union {
        int_type lit = 0;
        float_type flit;
    };
};

/*
 * B3 (plans/archived/vm-performance-roadmap.md): the PACKED 32-byte instruction -
 * exactly two per cache line (the old shape was 56 bytes: two 16-byte
 * Operands whose 8-byte lit/flit unions forced alignment padding around
 * their 2 tag bytes + 4-byte slot). The packing: `slot` and `lit` are
 * MUTUALLY EXCLUSIVE (is_lit discriminates), so each operand is ONE 8-byte
 * payload; the two tag bits per operand live in the shared `opflags` byte;
 * `aop` is a 1-byte enum. `Operand` (above) SURVIVES as the codegen-side
 * VALUE type (int_lit()/slot_op()/float_lit(), the compile_* plumbing) -
 * an Instr packs one in via set_a/set_b and hands one back via a()/b();
 * the HOT readers use the direct field accessors (a_slot()/a_lit()/...)
 * so no unpacking happens in the dispatch loop.
 */
struct Instr {
    OpCode op;
    Op aop = Op::invalid;   /* IntBin: arith op; JumpUnlessIntCmp: compare op */
    /* a: bit0 = is_lit, bits1-2 = lit_kind; b: bit3 = is_lit, bits4-5.
     * bit6 (C1c): the ELEM-BOOL hint on StoreElemInt - codegen proved
     * the stored value a BOOL literal, so the base is (almost always)
     * an array<bool>; the JIT's hoist pick guards kind bools instead of
     * ints. ADVISORY only: a wrong hint fails the runtime kind guard
     * and the loop runs its cold twin - semantics never depend on it.
     * Rides the stored opflags byte in a .myv unchanged (the byte was
     * always stored whole); set_a/set_b mask only their own bits.
     * bit7 remains free. */
    uint8_t opflags = 0;
    int target = -1;    /* Jump dest; IntBin dst
                         * slot; JumpUnlessIntCmp jump dest */
    int target2 = -1;   /* secondary operand (op-specific) */
    /* The packed operand payloads: a frame SLOT (as a small int; -1 = the
     * default "unset" slot, preserving the old default Operand's slot),
     * an int/bool immediate, or a float immediate's bits. */
    int64_t pa = -1;
    int64_t pb = -1;

    bool a_is_lit() const { return opflags & 1; }
    bool elem_bool_hint() const { return opflags & 0x40; }
    void set_elem_bool_hint() { opflags |= 0x40; }
    /*
     * #111: on a CAPTURE op (LoadCaptureV / StoreCaptureV), bit 0x40
     * instead means "the captured variable is a PROVEN int/float".
     * Sharing the bit with `elem_bool_hint` is safe for the reason
     * `struct_checked` gives for bit 7: these flags are per-OPCODE and
     * the two opcode families do not overlap. `set_a`/`set_b` mask only
     * their own bits (0x07 / 0x38), so the flag survives them.
     *
     * WHAT IT BUYS. A capture read/write is the boxed 32-byte
     * EvalValue copy with a runtime reference check on each side -
     * TWENTY emitted instructions apiece. `start++` inside
     * `func [start] { start++; return start; }` therefore costs 40 of
     * its fragment's 83 Ir, for one `add`, because there is no typed
     * capture op and the boxed path cannot know the value is an int.
     * The inferencer does know: this flag carries that proof to the
     * JIT, which then copies 8 payload bytes and skips both checks.
     *
     * ⛔ A HINT, NEVER A REQUIREMENT: the VM ignores it entirely and
     * the JIT may too. Only a WRONGLY SET flag is unsound - it would
     * skip a release (a leak) or tear a reference into 8 bytes - so it
     * is set ONLY where the inferencer's `TypeHint` is in hand.
     */
    bool cap_scalar() const { return opflags & 0x40; }
    void set_cap_scalar() { opflags |= 0x40; }
    /* G4: LoadStructFieldInt/Float in its SUBSCRIPT form (`a[i].f`) - it must
     * wrap a negative index, bounds-check, and serve a PROMOTED general array,
     * none of which the struct-foreach form needs. A flag on the SAME opcode
     * rather than a new one: bit 7 is the last free one in this byte, which is
     * already serialized, so no ordinal moves and no .myv version bump. */
    bool struct_checked() const
    {
        ML_CHECK(op == OpCode::LoadStructFieldInt
                 || op == OpCode::LoadStructFieldFloat);
        return opflags & 0x80;
    }
    void set_struct_checked() { opflags |= 0x80; }
    /*
     * #120: on a CALL op (CallV / CachedCallV), bit 0x80 instead means
     * "the callee's RETURN is a proven non-opt int/float/bool", i.e.
     * the dst slot can never hold a reference. Sharing the bit is the
     * same argument `cap_scalar` makes for 0x40 - the two opcode
     * families do not overlap - but stated as an ML_CHECK in BOTH
     * accessors rather than as a comment, because "an && over a family
     * is a table that does not look like one" (CLAUDE.md) and this
     * one's failure mode is a LEAKED REFERENCE. Ask the wrong family
     * and the build aborts by name instead of answering plausibly.
     *
     * WHAT IT BUYS. `op_writes_scalar` is keyed on the OPCODE and so
     * must answer "a call returns anything"; the inferencer knows
     * better per SITE, and `annotate_hints` already stamped it as the
     * CallExpr's own `th`. Without this every call-result temp is
     * reference-carrying for the whole chunk - `fib$0` lists five -
     * which costs the return path's release scan on EVERY call and
     * blocks the frameless tier's `ref_slots` EMPTY condition.
     *
     * ⛔ A HINT, NEVER A REQUIREMENT, and only a WRONGLY SET one is
     * unsound (it would skip a release). It is set ONLY from `th`,
     * which annotate_hints stamps solely for a SETTLED, CONCRETE,
     * NON-OPT scalar - so a `dyn` callee is never claimed. Reassigning
     * the callee cannot break it: a signature-CHANGING assignment is
     * refused by the function-subtyping rule, a signature-PRESERVING
     * one keeps the return type, and a non-function throws
     * NotCallableEx without writing the dst.
     */
    bool ret_scalar() const
    {
        ML_CHECK(op == OpCode::CallV || op == OpCode::CachedCallV);
        return opflags & 0x80;
    }
    void set_ret_scalar() { opflags |= 0x80; }
    /*
     * Q2: on a container STORE op, bit 0x80 means "checked" - the store
     * goes through `dyn`, so the value is checked against the container's
     * own type at the write (Construct::ct_store; ct_fit, eval.h), and
     * the JIT's inline store tier leaves it to the helper. Sharing the
     * bit with struct_checked / ret_scalar is the argument they make -
     * the opcode families do not overlap - stated as an ML_CHECK, so
     * asking the wrong family aborts by name.
     */
    static bool ct_store_op(OpCode o)
    {
        return o == OpCode::StoreElemValue || o == OpCode::DictStore
            || o == OpCode::StoreElem2V || o == OpCode::StoreElemChainV
            || o == OpCode::StoreLValueChainV;
    }
    bool ct_checked() const
    {
        ML_CHECK(ct_store_op(op));
        return opflags & 0x80;
    }
    void set_ct_checked()
    {
        ML_CHECK(ct_store_op(op));
        opflags |= 0x80;
    }
    bool b_is_lit() const { return opflags & 8; }
    Operand::LitKind a_kind() const {
        return static_cast<Operand::LitKind>((opflags >> 1) & 3);
    }
    Operand::LitKind b_kind() const {
        return static_cast<Operand::LitKind>((opflags >> 4) & 3);
    }
    int a_slot() const { return static_cast<int>(pa); }
    int b_slot() const { return static_cast<int>(pb); }
    int_type a_lit() const { return static_cast<int_type>(pa); }
    int_type b_lit() const { return static_cast<int_type>(pb); }
    float_type a_flit() const {
        float_type f;
        std::memcpy(&f, &pa, sizeof f);
        return f;
    }
    float_type b_flit() const {
        float_type f;
        std::memcpy(&f, &pb, sizeof f);
        return f;
    }

    /* Unpack a full codegen-side Operand (the cold pass-by-const-ref
     * sites); the hot readers use the field accessors above. */
    Operand a() const {
        Operand o;
        o.is_lit = a_is_lit();
        o.lit_kind = a_kind();
        if (o.is_lit) {
            if (o.lit_kind == Operand::LitKind::f)
                o.flit = a_flit();
            else
                o.lit = a_lit();
        } else {
            o.slot = a_slot();
        }
        return o;
    }
    Operand b() const {
        Operand o;
        o.is_lit = b_is_lit();
        o.lit_kind = b_kind();
        if (o.is_lit) {
            if (o.lit_kind == Operand::LitKind::f)
                o.flit = b_flit();
            else
                o.lit = b_lit();
        } else {
            o.slot = b_slot();
        }
        return o;
    }

    void set_a(const Operand &o) {
        opflags = static_cast<uint8_t>(
            (opflags & ~0x07u)
            | (o.is_lit ? 1u : 0u)
            | (static_cast<unsigned>(o.lit_kind) << 1));
        if (o.is_lit && o.lit_kind == Operand::LitKind::f)
            std::memcpy(&pa, &o.flit, sizeof pa);
        else
            pa = o.is_lit ? o.lit : o.slot;
    }
    void set_b(const Operand &o) {
        opflags = static_cast<uint8_t>(
            (opflags & ~0x38u)
            | (o.is_lit ? 8u : 0u)
            | (static_cast<unsigned>(o.lit_kind) << 4));
        if (o.is_lit && o.lit_kind == Operand::LitKind::f)
            std::memcpy(&pb, &o.flit, sizeof pb);
        else
            pb = o.is_lit ? o.lit : o.slot;
    }
    /*
     * The DUAL form: a few ops (the CallBuiltinLV family incl. AppendV, and
     * the chain stores) used the old 16-byte Operand's `slot` AND `lit` as
     * TWO independent int fields at once (pool idx + arg0-slot kind, chain
     * idx + base kind, ...). The packed payload carries both as int32
     * halves via these DEDICATED accessors - an op uses EITHER the plain
     * a_slot()/a_lit() view OR the dual view, never both (documented per
     * op at its emit site). Both halves are int32-range by construction
     * (pool indices, frame slots, 0-2 kinds).
     */
    int a_dual_lo() const { return static_cast<int>(static_cast<int32_t>(pa)); }
    int a_dual_hi() const { return static_cast<int>(pa >> 32); }
    void set_a_dual(int lo, int hi) {
        pa = static_cast<int64_t>(static_cast<uint32_t>(lo))
             | (static_cast<int64_t>(hi) << 32);
        opflags = static_cast<uint8_t>(opflags & ~0x07u);  /* not a lit */
    }
    int b_dual_lo() const { return static_cast<int>(static_cast<int32_t>(pb)); }
    int b_dual_hi() const { return static_cast<int>(pb >> 32); }
    void set_b_dual(int lo, int hi) {
        pb = static_cast<int64_t>(static_cast<uint32_t>(lo))
             | (static_cast<int64_t>(hi) << 32);
        opflags = static_cast<uint8_t>(opflags & ~0x38u);  /* not a lit */
    }

    void swap_ab() {
        const Operand ta = a(), tb = b();
        set_a(tb);
        set_b(ta);
    }
};

/*
 * Q2: the operator WORD a JIT container-store helper takes
 * (jit_dict_store, jit_store_elem_value, jit_store_elem2,
 * jit_store_elem_chain, jit_store_lvalue_chain): the Expr14 operator,
 * plus STORE_WORD_CHECKED when the store is checked against the
 * container's own type (Instr::ct_checked) - one argument, so no
 * helper's register ABI moved.
 */
constexpr int_type STORE_WORD_CHECKED = 0x100;
inline int_type store_op_word(const Instr &in)
{
    return static_cast<int_type>(static_cast<int>(in.aop))
         | (in.ct_checked() ? STORE_WORD_CHECKED : 0);
}
inline Op store_word_op(int_type w)
{
    return static_cast<Op>(w & 0xff);
}
inline bool store_word_checked(int_type w)
{
    return (w & STORE_WORD_CHECKED) != 0;
}

static_assert(sizeof(Instr) == 32,
              "the B3 packed instruction - two per cache line; a new field "
              "must fit the layout above, not grow it");

/*
 * The CODEGEN-ONLY instruction (B3 stage 2): `node_idx` indexes the Codegen
 * object's ast_nodes registry - the splice-stable handle extract_locs uses
 * to harvest an op's error carets into the loc side table (ops vectors are
 * rolled back / spliced / compacted during codegen, so the association must
 * ride INSIDE the element). The runtime `Instr` above cannot hold it AT THE
 * TYPE LEVEL: codegen builds a vector<CgInstr>, extract_locs/verify_ast_free
 * consume it, and codegen_chunk SLICES the Instr sub-objects into
 * Chunk::code - so "no op references an AST node at runtime" is enforced by
 * the type system, not an assert (verify_ast_free still checks the handles
 * were all CONSUMED). Implicitly constructible from Instr so plain emit
 * sites need no change.
 */
struct CgInstr : Instr {
    int32_t node_idx = -1;
    /* #76: an optional SEPARATE node for the LOC record only - a div/mod's
     * div0 carets the DIVISOR operand, but the op's inlined-at chain must
     * stay the CHAIN node's (a substituted-arg divisor can carry a
     * SHALLOWER chain, which would drop virtual frames). -1 = the loc comes
     * from node_idx as before. Codegen-transient like node_idx. */
    int32_t loc_node_idx = -1;
    /* #127: an optional SEPARATE node for the store BASE's span -> the
     * base_locs table. A container store needs BOTH carets (the whole lvalue
     * for an OOB, the base identifier alone for an unbound global) and
     * node_idx can only carry one. -1 = this op records no base caret.
     * Codegen-transient like node_idx. */
    int32_t base_node_idx = -1;
    /* RULE 2: an optional THIRD node - the whole compound expression
     * (`lv OP= rhs`, an inc-dec) of a store op -> the op_locs table, the
     * caret an OPERATION error takes while node_idx/locs carries the
     * lvalue's. -1 = a plain store, or an op with no such error.
     * Codegen-transient like node_idx. */
    int32_t op_node_idx = -1;
    /* #97 E1: the closure_defs index of the callee this CallValueV site
     * can reach, from #116's callee-set stamp - or -1 for "not named".
     * Codegen-transient like node_idx: it becomes a pc-keyed entry in
     * Chunk::value_callees when the chunk is finalized, because the pc
     * is not known until then. `callee_def_idx2` (#97 E3) is the second
     * candidate of a TWO-WAY site, recorded as a second entry at the same
     * pc. */
    int32_t callee_def_idx = -1;
    int32_t callee_def_idx2 = -1;
    /* #97 (#72): the third and later candidates, -1 past the last */
    int32_t callee_def_more[ML_VALUE_CANDS_HARD - 2] = {
        -1, -1, -1, -1, -1, -1 };
    /* #97 closure inlining step 1b: each argument's PROVEN kind at a
     * named CallValueV or a CallV site, two bits per argument (1 = exactly an int -
     * not a bool, 2 = a float, 0 = not proven), arguments 0..15. Read by
     * the splice to drop a typed parameter's bind when it is the
     * identity. Codegen-transient: it becomes Chunk::call_arg_kinds. */
    uint32_t arg_kinds = 0;
    /*
     * The INHERITED inlined-at chain: the chain of the innermost compiled
     * AST node (statement or expression) this op was emitted for. An op
     * whose carets live in a POOL (chain_locs, member_keys, ...) carries
     * no node, so without this it recorded no inline_ctxs entry and a
     * throw from it lost every virtual frame the tree-walker renders -
     * which reaches them through ANY tagged ancestor's Construct::eval,
     * not only the op's own node. extract_locs uses it when the op's
     * node has no chain of its own. Codegen-transient like node_idx.
     */
    const InlineCtx *inl = nullptr;
    CgInstr() = default;
    CgInstr(const Instr &i) : Instr(i) {}
};

/*
 * Native-AOT fragment buffer (plans/archived/native-aot.md; jit.cpp): an mmap'd,
 * W^X (RW -> RX flipped) region holding this chunk's compiled fragments.
 * Move-only (munmap on release); NEVER serialized (`.myv` stays portable
 * - the AOT pass re-runs after load); null on unsupported platforms or
 * under -nj / MYLANG_JIT=0.
 */
struct NativeCode {
    void *base = nullptr;
    size_t len = 0;

    /* -vdj debug annotation: per fragment, the native byte offset (from
     * `base`) where each VM op's machine code begins, paired with that
     * op's (post-remap) pc, its PRE-remap pc and a COPY of the op
     * itself. The copy is what keeps a delete-originals fragment (#56)
     * readable: the rebuilt `code` holds only the EnterNative head, so
     * every mark's post-remap pc named it and the dump read
     * `; vm pc 0: enter.nat` at every boundary of main - the op each
     * native sequence belonged to was unrecoverable, on exactly the
     * fragment the call protocol is measured in. Populated ONLY when
     * g_jit_annotate is set (the -vdj dump); empty on a normal run.
     * The disassembler uses these to interleave "; pc N" markers and to
     * resync its decode per op. */
    struct OpMark { uint32_t off; uint32_t vm_pc; uint32_t orig_pc;
                    Instr orig; };
    struct Frag { uint32_t start, len; std::vector<OpMark> marks; };
    std::vector<Frag> frags;

    NativeCode() = default;
    NativeCode(NativeCode &&o) noexcept
        : base(o.base), len(o.len), frags(std::move(o.frags)) {
        o.base = nullptr;
        o.len = 0;
    }
    NativeCode &operator=(NativeCode &&o) noexcept {
        release();
        base = o.base; len = o.len; frags = std::move(o.frags);
        o.base = nullptr; o.len = 0;
        return *this;
    }
    NativeCode(const NativeCode &) = delete;
    NativeCode &operator=(const NativeCode &) = delete;
    ~NativeCode() { release(); }
    void release() noexcept;   /* munmap; jit.cpp (no-op when null) */
};

/*
 * G1 NO-RECORD TIER, STEP 1 (plans/archived/g1-no-record-tier.md): one entry per
 * EMITTED sync-call site - the pc-keyed side table the tier will later
 * rebuild frames from. At namespace scope (not nested in Chunk) so jit.h
 * can name it through a forward declaration.
 *
 * ONE logical site has TWO return addresses: the M5a stack switch emits
 * `call rdx` twice (the switched and the plain path), and both map back
 * to this one entry.
 *
 * Entries are separately heap-allocated because their ADDRESS is baked
 * into the fragment (the record's norec_site store and the verify call's
 * argument) - the CalleeCache rule.
 */
struct NorecSite {
    const Chunk *caller = nullptr;   /* the chunk whose code calls */
    uint32_t call_pc = 0;            /* the call op's pc at emit time */
    int32_t dst = -1;                /* caller slot for the result */
    uint64_t site_loc = 0;           /* baked line<<32|col (#88's) */
    uint8_t op = 0;                  /* the call's OpCode, as u8 */
    const void *caller_desc = nullptr;  /* STEP 3b: the FuncDescriptor of
                                      * the function whose chunk contains
                                      * this call - known at emit time.
                                      * The frame BELOW a call is this
                                      * function, so a frame's descriptor
                                      * is reconstructible from the site of
                                      * the frame ABOVE it. null for main
                                      * (no stable descriptor), matching
                                      * main's null-desc boundary record. */
    bool leaf = false;               /* a #55 native-leaf direct call - no
                                      * record is pushed at all; registered
                                      * so the entry RA check can resolve
                                      * its return address (step 2) */
    /* #97 increment 2: a FRAMELESS call - the callee built its window on
     * the native stack (Chunk::frameless_entry_off); no record, no
     * segment space, the residue's dst word carries bit 0. The walkers
     * must not expect a segment window for such a frame. */
    bool frameless = false;
    uint32_t resume_pc = 0;          /* STEP 4-i: the POST-CALL entry-stub
                                      * pc in `caller` - where the flat
                                      * (JIT_RET_SWITCH) driver re-enters
                                      * the caller once the callee
                                      * completes. The SAME local feeds
                                      * this and the slow helper's rdx at
                                      * the emit site, so the two cannot
                                      * drift. The -3 materializer (design
                                      * 4d) rebuilds a record-less frame's
                                      * record with it. 0 for a leaf site
                                      * (a leaf callee makes no calls, so
                                      * no -3 originates below one). */
    int32_t inline_chain = -1;       /* STEP 4-v: the site's inlined-at
                                      * chain + pool (#88's pair, the same
                                      * values emit_bake_call_site bakes
                                      * into the side channel) - the
                                      * record-less unwind flushes a
                                      * frame's virtual call-site frames
                                      * from here, where the record path
                                      * reads the side-channel stamp. -1 =
                                      * no chain (the common case). */
    const void *inline_pool = nullptr;
    size_t off_switched = 0;         /* emit-time offsets of the two */
    size_t off_plain = 0;            /* return addresses            */
    const void *ret_switched = nullptr;  /* absolute - filled when the
                                          * fragment is placed */
    const void *ret_plain = nullptr;
};

struct Chunk {
    std::vector<Instr> code;
    /*
     * Scratch frame slots the register machine needs for expression
     * intermediates, laid out ABOVE the resolved locals: temps occupy
     * [slot_count, slot_count + n_temps). vm_execute sizes the frame to fit
     * them. Zero when no native expression needed a temp.
     */
    int n_temps = 0;
    /*
     * The number of live dict-iterator state slots vm_run_chunk must allocate
     * (max iter_id + 1). Sized like n_temps; one per native dict foreach in the
     * chunk (nested/sequential get distinct ids). See the DictIter ops.
     */
    int n_dict_iters = 0;

    /*
     * #78 step B: the HANDLER TABLE - one entry per try REGION (indexed by
     * the region id the exception ops carry), describing the region's catch
     * clauses and its shared finally as DATA rather than as the interpreted
     * CatchTest/Reraise chain that step D deleted.
     *
     * This is the redesign's point: the raise path MATCHES here and jumps
     * straight to a catch BODY (ordinary, entry-mapped code), so the matcher
     * ops left the bytecode entirely - a deleted native run then has no
     * un-deletable "matcher pc" to dispatch into, which is what kept every
     * try/catch run interpreted (plans/archived/model-flip.md).
     *
     * PRIMARY data (built by compile_native_try, not derived - the chain it
     * could have been derived from is gone), hence serialized. Every pc in
     * it is REMAPPED by each transformation that moves code (the peephole's
     * threading + compaction, both JIT remaps) and range-checked afterwards
     * by verify_handler_sites (ASSERTS-only), so a missed remap is a loud
     * abort rather than a wrong catch at runtime. It is also a ROOT of the
     * peephole's reachability DFS: a catch body has no in-code predecessor.
     */
    struct HandlerClause {
        int32_t types_idx;   /* catch_types index, or -1 = the catch-all */
        int32_t bind_slot;   /* `catch (T as e)` frame slot, or -1 */
        int32_t body_pc;     /* the clause's catch body */
    };
    struct HandlerSite {
        std::vector<HandlerClause> clauses;
        int32_t fin_pc = -1;      /* the shared finally (Lfin), or -1 when
                                   * the try has none: then a no-match
                                   * RE-RAISES to the next handler out */
        /*
         * Question 12, a CHAIN MARKER: the region whose parked exception an
         * exception leaving this region's body remembers (its context), or
         * -1. A try's catch bodies run under a guard region chaining to the
         * try (the dispatch parks every caught exception there), and each
         * RERAISE copy of a finally - the one the dispatch enters, never a
         * normal exit - under a marker chaining to the region that parked
         * the propagating exception. The dispatch reads it as it pops the
         * region (vm_dispatch_exc_body).
         */
        int32_t chain = -1;
    };
    std::vector<HandlerSite> handler_sites;   /* indexed by region id */

    /*
     * #78 step 2: the number of TRY REGIONS in this chunk. Each `try` gets a
     * chunk-static monotonic REGION ID baked into its exception ops
     * (PushHandler/SetPend/EndFinally/Rethrow), indexing
     * the frame's slice of the activation's per-region {exc, pend} stack -
     * the nesting-correct home of the caught exception a `rethrow`
     * re-raises and the pending action a `finally` resumes (one shared
     * per-record pair CLOBBERED under same-frame nesting; see VmPendState,
     * vm.cpp). Sizes the slice exactly like n_dict_iters sizes the
     * dict-iterator slice. Serialized (a .myv restores it).
     */
    int n_trys = 0;

    /*
     * 2026-07-18 profile #2: the slots of THIS chunk's frame that can EVER
     * hold a NON-TRIVIAL (>= t_str, refcounted) value - the param slots
     * (minus int/float-coerced ones) plus every dst of a non-scalar-writing
     * op; a chunk with an unauditable (barrier) op lists ALL slots. Sorted.
     * pop_window's and VmInvoker::invoke's reference-release scans iterate
     * ONLY these instead of the whole window - the fib-class all-scalar
     * frame and the tight comparator skip the O(nslots) walk entirely. A
     * VM_HARDENING build re-scans the full window and asserts nothing
     * non-trivial survived outside the list (the audit net).
     */
    std::vector<int32_t> ref_slots;

    /*
     * #97 CB5: `ref_slots` computed with NO parameter seeds - the slots a
     * frame can hold a reference in when every parameter was bound a RAW
     * SCALAR, so only the body's own writes can put one there. Its one
     * consumer is VmInvoker::call_scalars' post-call release scan; the
     * same VM_HARDENING whole-window audit follows it. Derived with
     * ref_slots by the same call (compute_ref_slots), never stored.
     */
    std::vector<int32_t> ref_slots_raw;

    /*
     * #106 phase 2 - THE NON-NEGATIVE SLOTS: frame slots this chunk can
     * only ever observe holding a value >= 0. Consumed by the JIT's
     * power-of-two div/mod reduction, where it deletes the whole
     * sign-bias sequence: MyLang's `%` TRUNCATES, so `x % 2^k` needs
     * four instructions of bias to answer -1 for `-5 % 4` - but a
     * dividend that cannot be negative needs only `and x, 2^k-1`, and
     * `x / 2^k` only `sar x, k`.
     *
     * DERIVED, therefore NOT SERIALIZED: `compute_nonneg_slots`
     * (codegen.h) is a pure function of the FINAL code + `consts` +
     * `handler_sites`, and the loader re-runs it, exactly as it re-runs
     * `build_boxed_ops`. That is single-source-of-truth as much as it is
     * bytes: the fact the JIT bakes into an emitted `and` is computed by
     * the same function on both paths, so an image and a fresh compile
     * cannot disagree about it. It is also why the analysis may read
     * ONLY chunk data - the parameter seeds `compute_ref_slots` receives
     * do not exist at load time.
     *
     * Sorted. See compute_nonneg_slots (codegen.cpp) for the rule and
     * for why `<` and a step of exactly +1 are both load-bearing.
     */
    std::vector<int32_t> nonneg_slots;

    /* Native-AOT fragments (see NativeCode above). */
    NativeCode native;

    /*
     * G1: the CALLEE CACHE - one cell per EMITTED inline call site, holding
     * the `FuncDescriptor *`s that last passed that site's callee-PROPERTY
     * guards (fast_bind, the arity match, a compiled chunk, a native sync
     * entry, plain_frame). Every one of those is fixed once the descriptor
     * and its chunk exist, so a pointer match re-establishes all five and
     * the emitted push jumps straight to the mutation phase.
     *
     * TWO entries, not one, and 76_funcval_dispatch is why: it dispatches
     * through `ops[i % 2]`, so a one-entry cache missed on EVERY call and
     * measured +0.56% - the textbook monomorphic-inline-cache failure, on
     * the very bench this arc is named after. A miss shifts (entry 0 takes
     * entry 1, entry 1 takes the new callee), so an alternating pair
     * reaches steady-state hits after two calls. Entry 0 costs a hit
     * exactly what one entry did, so two is never worse.
     *
     * `coerce` is a THIRD entry, for a callee whose parameters need the
     * bind-time coercion. It is kept apart rather than sharing the pair
     * because the two hits are not the same thing: a plain hit goes
     * straight to the push, while a coercing one must still run the
     * per-argument type checks (those depend on the ARGUMENT VALUES, which
     * no descriptor match can re-establish - only the five descriptor
     * PROPERTIES are cached). Being third, it is tested only after both
     * plain entries have missed, so a fast_bind site pays nothing for it.
     *
     * A `FuncDescriptor *` is one of the codebase's STABLE identities
     * (program-lifetime, owned by the VmProgram) - unlike a `FuncObject *`,
     * which is refcounted and whose freed address a later closure can
     * reuse, so caching on THAT would be the classic stale-identity bug.
     *
     * Each cell is separately heap-allocated so its ADDRESS - baked as an
     * immediate into the fragment - cannot move as later sites are added.
     * DERIVED, never serialized, exactly like `native`: a loaded image's
     * JIT pass re-emits the sites and builds its own cells.
     */
    struct CalleeCache {
        const void *desc[2] = { nullptr, nullptr };  /* fast_bind callees */
        const void *coerce = nullptr;                /* the coercing one */
    };
    std::vector<std::unique_ptr<CalleeCache>> call_caches;

    /*
     * G1 NO-RECORD TIER, STEP 1: the emitted sync-call site table (the
     * NorecSite struct is at namespace scope above Chunk so jit.h can name
     * it through a forward declaration). Emitted in every build, and USED
     * BY NOTHING except the TESTS shadow verification - the point of step
     * 1 is that the table survives millions of comparisons against the
     * live records before anything depends on it. DERIVED, never
     * serialized: a loaded image's JIT pass re-emits the sites, exactly
     * like `native` and `call_caches`.
     */
    std::vector<std::unique_ptr<NorecSite>> norec_sites;

    /*
     * G1 THE IN-PLACE ARGUMENT (#162): the per-site (dst, src) staging
     * pairs a fused call site did NOT emit, so its COLD arms can
     * materialise the argument run before handing it to a C++ tier that
     * reads it (jit_stage_args). One separately-allocated vector per
     * site, for the same reason CalleeCache cells are: the address is
     * baked as an immediate and must not move as later sites are added.
     * DERIVED, never serialized - the fusion is decided at emit time from
     * the code itself, so a loaded image's JIT pass rebuilds it (and a
     * HOSTILE image cannot inject one, which is why this is not a
     * bytecode fact - see #137's layering).
     */
    std::vector<std::unique_ptr<std::vector<int32_t>>> arg_stage_pools;

    /* 4-v: the PRE-DELETION body contained a CachedCallV (scanned by
     * NorecOkGuard's ctor, before deletion turns every op into
     * EnterNative). A record-less frame must never acquire a live
     * per-frame pure cache - its return arm has no record to stash it
     * through - so such a chunk fails the norec gate. Derived, never
     * serialized (like norec_ok). */
    bool norec_had_cached = false;

    /*
     * #55 native calls: this chunk's WHOLE body is a single fully-native run
     * ending in ReturnV, compiled to ONE fragment at `native_entry_off` (a
     * byte offset from native.base). Such a body is a LEAF - it makes no calls,
     * so it is C-stack-bounded - and a caller fragment can `call` it directly
     * (STEP 2). false unless jit_compile_chunk proved it; recomputed on every
     * (re-)compile, so NOT serialized (like NativeCode itself).
     */
    bool native_leaf = false;
    /* G1 step 4 (DERIVED, never serialized - recomputed after every
     * (re)compile like native_leaf): jit_chunk_norec_ok(this) - may a
     * frame RUNNING this chunk skip its call record? Read at RUNTIME by
     * the emitted push (the callee is dynamic), which marks the frame
     * residue-consumable only when its body can never resume through
     * the interpreter mid-body. */
    bool norec_ok = false;
    size_t native_entry_off = 0;
    /* Lever 1 step 5 (fragment-inline sync call): when the compiled body
     * STARTS with an EnterNative (code[0]), the fragment offset a sync
     * caller may `call` DIRECTLY; -1 = the body starts interpreted (the
     * sync path must go through vm_dispatch). Derived post-JIT, never
     * serialized (like NativeCode). */
    int64_t sync_entry_off = -1;
    /*
     * #97 increment 2: the FRAMELESS ENTRY (derived post-JIT, never
     * serialized, -1 = none). A second prologue for a `frameless_ok`
     * body. THE CALLER BUILDS THE WINDOW (increment 3, W1): the site
     * reserves N*48 bytes on ITS native stack, fills the parameter
     * slots (the bind - scalar copy, or the reference bind helper),
     * writes t_none over every other slot's type word, pushes the
     * residue ([dst|1][captures]) below it and calls. So in the
     * callee the window is at a FIXED offset from its frame anchor:
     * [rbp+8] the return address, [rbp+16] the caller's captures,
     * [rbp+24] the dst word, [rbp+32..] the window - and the entry is
     * `frag_entry; lea rbx, [rbp+32]; act.vframe = rbx; establish;
     * jmp`. No segment, no record, no record-less fork, no argument
     * copy of its own. The body, the return arm and the exit epilogues
     * are SHARED with the recorded entry - a frameless frame is told
     * apart at its return by `rbx == rbp+32` (a segment window can
     * never sit there), its teardown is frag_ret's absolute
     * `lea rsp, [rbp-K]`, and the site drops the residue and the
     * window together on both return paths.
     */
    int64_t frameless_entry_off = -1;
    /* #97 G1: the frameless entry's ABSOLUTE address once placed (null =
     * none). A site calling a CALLING callee reads it at RUN time - an
     * immediate would need the callee placed first, and mutual recursion
     * has no such order - and declines when it is null. */
    void *frameless_entry_abs = nullptr;

    /* Live dyn-foreach iterator state slots (max iter_id + 1); one per native
     * ForeachDyn in the chunk. See the ForeachDyn ops. */
    int n_dyn_iters = 0;

    /*
     * DERIVED (never serialized; recomputed by `set_plain_frame`): true when
     * this chunk owns NO per-frame side state at all - no try regions, no dict
     * iterators, no dyn iterators. Such a frame provably cannot have moved any
     * of the four watermarks between its push and its pop:
     *
     *   - handlers: only a PushHandler moves it, and those exist only in a
     *     chunk with n_trys > 0;
     *   - dict_iters / dyn_iters / pends: push_window grows each slice ONLY by
     *     this chunk's own count, and every deeper frame's pop trims back to
     *     its own base, which is >= ours.
     *
     * So pop_window can replace FOUR watermark comparisons with one test of
     * this flag (measured 15 -> 4 Ir per return; the frame pop is the #1 or #2
     * self-cost in every call-heavy benchmark). A hardened build ASSERTS all
     * four are actually unmoved, so a future op that pushes per-frame state
     * without a chunk count fails loudly instead of leaking it into the
     * caller's frame.
     *
     * G1 (2026-08-07): the EMITTED inline push (emit_sync_push_native) tests
     * the same flag on the CALLEE chunk, where it used to compare n_trys,
     * n_dict_iters and n_dyn_iters separately - a callee that owns any of
     * them needs push_window to grow its slice (and #78's pend_base), so it
     * declines to the C++ tier. Identical proof, one byte test instead of
     * three dword compares, and now BOTH ends of the protocol read one flag.
     */
    bool plain_frame = true;
    void set_plain_frame() {
        plain_frame = !n_trys && !n_dict_iters && !n_dyn_iters;
    }
    /*
     * #97 - THE FRAMELESS CANDIDATE (a REACH PROBE today; nothing reads
     * it to decide emission). The measured call budget says 71 of a
     * 142-Ir call is ACTIVATION BOOKKEEPING - the segment fit test, the
     * window advance, the record or its record-less fork, the residue
     * push/pop, the vframe and captures repoints, and a 26-instruction
     * residue RETURN arm. All of it exists so the interpreter can resume
     * mid-call and an unwind can rebuild frames.
     *
     * A callee that needs NONE of it could take its window off the
     * native stack (`sub rsp, N*48`) and return in five instructions.
     * This flag is that callee, and it is DERIVED (never serialized;
     * recomputed by codegen like `native_leaf`) so both ends of the
     * protocol read one fact:
     *   - `native_leaf`: one fully-native run over the whole body ending
     *     in ReturnV, so the body never exits to the interpreter;
     *   - `plain_frame`: no try region and no iterator slice for
     *     push_window to grow;
     *   - `ref_slots` EMPTY: no slot can hold a reference, so there is
     *     nothing to release at the return and nothing in the window an
     *     unwinder must see;
     *   - NO CALL OP: v1 is a true LEAF. A call would need its own
     *     window and would put a frame below this one on the rbp chain
     *     whose record the walk expects;
     *   - a bounded window, so a native-stack allocation is safe.
     *
     * ⛔ THE BACKTRACE IS NOT AT RISK, and that is worth stating because
     * it is the first thing to worry about. A frame is named from TWO
     * sources that are already disjoint: the PHYSICAL frames come from
     * the rbp chain (frag_entry pushes rbp then rbx first, so [rbp+8] is
     * the return address, [rbp] the caller's rbp and [rbp-8] the
     * caller's window - `norec_walk_chain`), and the VIRTUAL frames from
     * INLINING come from pc-keyed side tables baked at compile time -
     * the callee's own `inline_frames` at the raise pc
     * (`vm_flush_inline`) and the call site's `NorecSite::inline_chain`
     * (`vm_jit_stamp_call_site`). Neither consults rbp. A frameless
     * callee keeps the same prologue, so the physical chain is
     * unchanged, and changes nothing about either side table.
     */
    bool frameless_ok = false;
    /*
     * #97 E2: this frameless_ok body makes MyLang CALLS (CallV /
     * CachedCallV - the only call ops the gate admits). Such a body is
     * entered framelessly only when EVERY one of its call sites is itself
     * a frameless SELF site (decided at its own compile, jit_compile_chunk's
     * E2 pre-pass): a frame that can call is an ancestor, and the rule
     * that keeps an ancestor on the native stack sound is that a
     * depth-cap SWITCH never passes through it (docs/in-flight-tasks.md
     * 1.6). Derived beside frameless_ok, never stored.
     */
    bool frameless_calls = false;
    /*
     * REGCALL 1B: a frameless_ok chunk none of whose ReturnVs returns a
     * ref-listed slot - so every value it can return is TRIVIAL (the
     * ref_slots invariant) and travels back in registers: the frameless
     * return arm leaves the payload in RDX and the type word in RCX
     * (status -1 in RAX as ever) and never touches the dst word; every
     * frameless SITE of such a callee stores the pair into its dst
     * itself. Derived beside frameless_ok (jit_chunk_frameless_derive),
     * never stored - the site and the arm must read the same answer, and
     * a chunk's own code is the only input either has.
     */
    bool frameless_ret_regs = false;
    /*
     * #84 step 3: every value this chunk returns is an int or a bool
     * whose payload is its own truth value, so a BOUNDARY return (a
     * callback's return to C++) also leaves the payload in RDX - on the
     * inline arm and after the C++ slow tier alike - and VmInvoker's
     * inline test path reads `rdx != 0` instead of flow->value's type
     * and payload (jit_enter2). Derived beside the frameless facts
     * (jit_chunk_frameless_derive), never stored.
     */
    bool ret_truth_regs = false;
    /*
     * #97 increment 3 (W3): bit `s` set = window slot `s` is written ONLY
     * by ops that store it raw (payload + type word, never through
     * LValue::put) and is not ref-listed, so a frameless SITE building
     * this chunk's window may leave it uninitialised (nothing reads its
     * old state: jit_chunk_frameless_init_free). A parameter slot's bit
     * is meaningless - the fill writes every parameter. Derived from
     * the ops beside `frameless_ok`, BEFORE the originals are deleted
     * (#56 leaves `code` as one EnterNative), and never stored.
     */
    uint64_t frameless_init_free = 0;
    /*
     * 2026-09-22 (myv_fuzz small-60): bit `s` set = some path READS
     * window slot `s` before any instruction has WRITTEN it
     * (`chunk_read_before_write`, codegen.h). The frameless SITE
     * subtracts it from the LOCAL half of `frameless_init_free`:
     * "written only by raw ops" is vacuously true of a slot no op
     * writes, and such a slot left uninitialised is a read of stale
     * stack - which codegen never emits and a mutated image did. A
     * parameter's bit is set by construction (the bind is no
     * instruction) and is IGNORED - the fill writes every parameter.
     * Derived with the two above (`jit_chunk_frameless_derive`), never
     * stored.
     */
    uint64_t frameless_read_first = 0;
    /*
     * REGCALL step 2: bit `s` set = some native RETURN of this chunk
     * left slot `s`'s register-resident value unwritten (a pin, a
     * float pin, a spill home or a C3 type word that is not ref-listed
     * and is not the result) - the window dies with the frame, so the
     * write-back was dead. Only the hardened return audit reads every
     * slot, and a frameless window's never-written slot (a REGCALL
     * parameter that arrived in its pin) holds stale stack: the audit
     * skips exactly these bits. Set by the JIT at emit time, never
     * stored.
     */
    uint64_t ret_unflushed = 0;
    /*
     * #97 increment 3 (W4): this chunk's frameless callee runs without
     * ctx.captures being repointed to its FuncObject's capture slots - the
     * site skips the repoint, the return arm the restore, and the
     * frameless ENTRY loads the capture data pointer straight from the
     * FuncObject (rdx at the call) into the run's capbase register. True
     * iff no op in the body can reach `ctx->captures` at run time (the
     * plain capture ops go through capbase and its base-relative helper
     * twins; every other reader - a compound capture store, a closure
     * creation, an inc/dec, an append, a builtin-LV call, the kind-based
     * stores - refuses). WRITTEN BY THE JIT at this chunk's compile (the
     * claim of capbase is the allocator's), before main - the reader -
     * is compiled; never stored.
     */
    bool frameless_capbase = false;
    /*
     * #97 R4: this chunk is a frameless LEAF whose frameless path never
     * PUBLISHES the vframe (the lazy scheme of E2e, bet on and kept only
     * when the emission published nothing on that path - see
     * Emitter::vframe_pub_hot). A site calling it then leaves the
     * caller's vframe in place instead of restoring it after the call.
     * Written by the JIT at this chunk's compile; leaves compile first,
     * so every reader sees the settled value. Never stored.
     */
    bool frameless_vframe_quiet = false;
    /*
     * #97 increment 2 (F6): main NAMES this chunk at a site the shared
     * predicate (jit_frameless_callee) says will be frameless - so the
     * frameless ENTRY and the frameless RETURN ARM are worth emitting.
     * Set by jit_mark_frameless_wanted, a pre-pass over MAIN's code run
     * before any body is jitted (bodies compile first, main last, so a
     * body cannot know its callers otherwise). Without it every
     * frameless_ok chunk paid the arm's `cmp rbx, rsp; je` on EVERY
     * return - +2 Ir per call on 76_funcval_dispatch, whose value calls
     * reach a two-candidate set and are never frameless. Never stored:
     * derived at jit time, the loader runs the same pre-pass.
     */
    bool frameless_wanted = false;
    /*
     * The BOXED general-value path's constant pool: literal EvalValues baked at
     * codegen (a machine-code backend would put these in the data section),
     * each referenced by index from a LoadConstV. Empty until a boxed op needs
     * a literal operand.
     */
    std::vector<EvalValue> consts;
    /*
     * Debug info for the disassembler (-vd) ONLY - not consulted by the VM.
     * `slot_count` = the number of resolved-local slots; a register below
     * slot_count is a named variable, at/above it a scratch temp.
     * `slot_names[s]` is
     * that local's source name (empty for an unnamed/temp slot), so `-vd` can
     * print `s = s + i` instead of `r3 = r3 + r2`. Populated by codegen.
     */
    int slot_count = 0;
    std::vector<std::string> slot_names;

    /*
     * Loc SIDE TABLE (foundation for an AST-free bytecode). An op that can
     * throw
     * records its source Loc here as `{pc, start, end}` instead of carrying an
     * `Instr::node` AST pointer just for the caret - so the op becomes
     * self-contained (serializable, JIT-able) and `Instr` loses a `node` use.
     * Built by a post-codegen pass (extract_locs) over the finished chunk,
     * so the codegen's rollback logic is untouched; naturally sorted by pc
     * (the walk is ascending). Cold: read ONLY on the throw path via loc_at.
     */
    struct LocEntry { uint32_t pc; Loc start; Loc end; };
    std::vector<LocEntry> locs;

    /*
     * BASE-caret side table (#127). A container-STORE op has TWO error spans
     * and one `locs` entry cannot hold both: an OOB / key / type error carets
     * the WHOLE lvalue (`g[0]`, which is what `locs` records and what the
     * tree-walker marks), while an UNBOUND-GLOBAL base carets only the BASE
     * identifier (`g`) - the tree-walker's `Identifier::do_eval` throws with
     * the identifier's own span. Without this, every store form reported the
     * whole subscript, and the CHAIN stores (whose `locs` entry does not exist,
     * their per-step carets living in `chain_locs`) reported NO location at all
     * - a backtrace reading "line 0".
     *
     * Same shape and cost as `locs` - pc-keyed, ascending, binary-searched,
     * read ONLY on a throw path - and SPARSE: a store whose base can be a
     * global records one, and (2026-09-20, RULE 2) so does every USER CALL
     * op (CallV/CachedCallV/CallValueV), whose second caret is the ARGUMENT
     * LIST's span: a loc-less exception out of the call's setup - an arity
     * throw, the window push - is what the tree-walker's CallExpr::do_eval
     * carets there, while `locs` holds the whole call. A BIND COERCION
     * carets the one argument it rejected instead - the op's THIRD caret,
     * `arg_locs` below. Read by the interpreter's enter paths
     * (vm_stamp_setup_caret) and baked by the JIT's conveyance
     * (emit_exc_stamp's args form).
     */
    std::vector<LocEntry> base_locs;

    /*
     * THE COMPOUND-OPERATION CARETS (RULE 2): a store op running
     * `lv OP= rhs` (or an inc-dec) can fail in two places, and the
     * tree-walker carets them differently - reaching the lvalue (OOB, a
     * missing key, not-an-lvalue) at the LVALUE, the node that raised it
     * (which is what `locs` records for a store), and the OPERATION
     * (div0, a negative shift count, a type error, an overflow) at the
     * WHOLE compound expression, whose Construct::eval is the first to
     * stamp that loc-less throw. The VM reported the lvalue for both, and
     * a nested store - whose `locs` holds nothing, its per-step carets
     * living in `chain_locs` - reported NO location at all.
     *
     * So a compound store op records the whole expression's span here; a
     * raise out of the operation step carries Exception::op_caret, and a
     * stamp site selects on it (vm_stamp_caret, and the JIT's
     * emit_exc_stamp at run time). Same shape and cost as `locs` -
     * pc-keyed, ascending, binary-searched, read ONLY on a throw path -
     * and SPARSE: only a store op whose aop is a compound records one.
     * Every pc mover carries it (the JIT's remaps, the bytecode splice);
     * the loader bounds it (verify_chunk); docs/myv-format.txt 9.22.
     */
    std::vector<LocEntry> op_locs;

    /* Shared exact-match binary search over a pc-keyed, ascending loc table. */
    static bool loc_lookup(const std::vector<LocEntry> &tbl, size_t pc,
                           Loc &start, Loc &end)
    {
        size_t lo = 0, hi = tbl.size();
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (tbl[mid].pc < pc)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo < tbl.size() && tbl[lo].pc == pc) {
            start = tbl[lo].start;
            end = tbl[lo].end;
            return true;
        }
        start = Loc();
        end = Loc();
        return false;
    }

    /* The recorded Loc of the op at `pc` (exact match; sets start/end to {} and
     * returns false if this op recorded none). Binary search - O(log n) on the
     * error path only. */
    bool loc_at(size_t pc, Loc &start, Loc &end) const
    {
        return loc_lookup(locs, pc, start, end);
    }

    /* The STORE-BASE Loc of the op at `pc` (#127); false if none. */
    bool base_loc_at(size_t pc, Loc &start, Loc &end) const
    {
        return loc_lookup(base_locs, pc, start, end);
    }

    /* The COMPOUND-OPERATION Loc of the store op at `pc`; false if none. */
    bool op_loc_at(size_t pc, Loc &start, Loc &end) const
    {
        return loc_lookup(op_locs, pc, start, end);
    }

    /*
     * THE PER-ARGUMENT CARETS of a user call op (RULE 2, 2026-09-20) - the
     * op's THIRD caret. A BIND COERCION (`func f(int k)` handed a `dyn`
     * float) carets the FAILING ARGUMENT alone in the tree-walker
     * (stamp_args_loc reads `args->elems[i]` off the bind's recorded
     * index, Exception::bind_arg); `locs` holds the whole call and
     * `base_locs` the argument list, and neither can name ONE argument.
     * So CallV/CachedCallV/CallValueV record every argument's span here:
     * `arg_locs` is pc-keyed and ascending like the other two (exact-match
     * binary search, read ONLY on a throw path), each entry naming a run
     * `[first, first + n)` of `arg_loc_pool`. SPARSE - only the three
     * user-call ops record one (the generic dyn-callee op's CallSite
     * carries its own). The interpreter's enter paths read it
     * (vm_stamp_setup_caret); the JIT bakes `&arg_loc_pool[first]` into
     * the call site's conveyance stamp (emit_exc_stamp's args form, a
     * run-time select on the exception's bind_arg), so the pool's buffer
     * must be STABLE after codegen - the same rule as boxed_ops. Every pc
     * mover (the JIT's remaps, the bytecode splice) carries it; the loader
     * bounds it (verify_chunk); docs/myv-format.txt 9.21.
     */
    struct ArgLocEntry { uint32_t pc; uint32_t first; uint32_t n; };
    std::vector<ArgLocEntry> arg_locs;
    std::vector<ArgLoc> arg_loc_pool;

    /* The `idx`-th argument's Loc of the call op at `pc`; false if the op
     * recorded no per-argument carets or `idx` is past its count. */
    bool arg_loc_at(size_t pc, size_t idx, Loc &start, Loc &end) const
    {
        size_t lo = 0, hi = arg_locs.size();
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (arg_locs[mid].pc < pc)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo >= arg_locs.size() || arg_locs[lo].pc != pc
                || idx >= arg_locs[lo].n)
            return false;
        const ArgLoc &al = arg_loc_pool[arg_locs[lo].first + idx];
        start = al.start;
        end = al.end;
        return true;
    }

    /*
     * #97 E1 - THE NAMED CALLEE OF A VALUE CALL SITE.
     *
     * `CallValueV`'s callee is a runtime VALUE in a temp (a closure a
     * factory returned, a lambda in a variable), so the emitter has no
     * slot to read a descriptor from and `jit_baked_callee` declined
     * every such site. But #116's callee-set analysis NAMES it - a MUST
     * answer, |set| == 1 and not escaped - and stamps it on the AST as
     * `CallExpr::callee_fn`. This table carries that answer past the AST
     * teardown, as an index into THIS chunk's `closure_defs`.
     *
     * ⛔ IT IS A PREDICTION, AND THE EMITTED IDENTITY COMPARE IS THE
     * CHECK. Soundness does NOT rest on the analysis being right: the
     * baked arm already compares the live callee's descriptor against
     * the baked one and falls to the generic tier on a mismatch (the
     * same compare a reassignable global slot takes under
     * `MYLANG_JIT_FORCE=bakecallee`). A wrong prediction costs a slow
     * path, never a wrong answer - which is why a stale or hostile
     * entry here cannot do worse than deoptimize, once `verify_chunk`
     * has bounded the index.
     *
     * Same shape as `locs`/`base_locs` - pc-keyed, ascending, binary
     * searched - and SPARSE: only a CallValueV whose callee the analysis
     * could name records one. Read ONLY at JIT-compile time, so the VM's
     * dispatch never touches it.
     *
     * #97 E3 (2026-09-20): a TWO-WAY site (`ops[i % 2]` reaching add_op
     * or sub_op) records TWO entries at the same pc, in the analysis's
     * candidate order - the encoding is unchanged (each entry is still
     * `pc, def`; the table is non-decreasing in pc). `value_callees_at`
     * returns both; `value_callee_at` - the single-candidate query the
     * generic push's bake asks - answers -1 for such a pc, so a two-way
     * site is UNNAMED to every consumer but the frameless dispatch.
     * #72 (2026-09-29): a GUARD-CHAIN site records every candidate, up
     * to ML_VALUE_CANDS_HARD (8) entries at one pc; only the bytecode
     * splice consumes more than two (the frameless dispatch declines).
     */
    struct CalleeName {
        uint32_t pc;
        int32_t def;              /* index into this chunk's closure_defs */
    };
    std::vector<CalleeName> value_callees;
    /*
     * #97 closure inlining step 1b: per CallV / named CallValueV pc, the
     * arguments' PROVEN kinds (CgInstr::arg_kinds' encoding). COMPILE-
     * TIME ONLY - filled at finalize, read by the bytecode inliner in the
     * same process, and CLEARED by it (its pcs die with the splice). It
     * is never serialized: the splice runs before an image is written and
     * never after one is loaded, so a loaded chunk has an empty table and
     * nothing asks. pc-ascending.
     */
    struct ArgKinds {
        uint32_t pc;
        uint32_t kinds;
    };
    std::vector<ArgKinds> call_arg_kinds;
    uint32_t call_arg_kinds_at(size_t pc) const
    {
        for (const ArgKinds &k : call_arg_kinds)
            if (k.pc == pc)
                return k.kinds;
        return 0;
    }

    /* the entries at `pc`: how many there are (every candidate of a
     * guard-chain site - #72), the first `cap` of them in `out` */
    int value_callees_at(size_t pc, int32_t *out, int cap = 2) const
    {
        size_t lo = 0, hi = value_callees.size();
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (value_callees[mid].pc < pc)
                lo = mid + 1;
            else
                hi = mid;
        }
        int n = 0;
        for (; lo < value_callees.size() && value_callees[lo].pc == pc;
               lo++, n++)
            if (n < cap)
                out[n] = value_callees[lo].def;
        return n;
    }

    /* The SINGLE named callee's closure_defs index for the op at `pc`, or
     * -1 - also for a two-way site (see value_callees_at). */
    int32_t value_callee_at(size_t pc) const
    {
        int32_t d[2];
        return value_callees_at(pc, d) == 1 ? d[0] : -1;
    }

    /*
     * INLINED-FRAME side table (P8 Inc 4 - backtrace parity for inlined code).
     * An op physically spliced from an INLINED function body records that
     * body's "inlined-at" chain here, so a backtrace crossing it reconstructs
     * the virtual inlined frames - the tree-walker gets them from
     * `node->inline_ctx` via `Construct::eval`, which native ops have no hook
     * for. SAME shape/cost as `locs`: sorted by pc, read ONLY on the throw path
     * (via inline_ctx_at).
     *
     * SERIALIZABLE (no AST pointer): the `InlineCtx*` chain is FLATTENED into
     * the `inline_frames` POOL (each entry pure data: name + params + call-site
     * loc + a PARENT INDEX into the same pool, -1 == root; a parent always has a
     * lower index), and the side table maps `pc -> a pool index`. `extract_locs`
     * interns each op's chain (deduping shared chains). This is the analogue of
     * the `chain_locs` per-step-loc pool - the last non-`locs` side table off
     * the AST.
     */
    struct InlineFrame {
        std::string callee_name;
        std::vector<std::string> params;
        Loc call_site;
        int32_t parent = -1;   /* index into inline_frames, -1 == root */
    };
    std::vector<InlineFrame> inline_frames;

    struct InlineEntry { uint32_t pc; int32_t frame; };  /* frame = pool index */
    std::vector<InlineEntry> inline_ctxs;

    /* The inline_frames index of the op at `pc`'s chain (exact match; -1 if
     * none). Binary search - O(log n), throw path only. */
    int32_t inline_frame_at(size_t pc) const
    {
        size_t lo = 0, hi = inline_ctxs.size();
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (inline_ctxs[mid].pc < pc)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo < inline_ctxs.size() && inline_ctxs[lo].pc == pc)
            return inline_ctxs[lo].frame;
        return -1;
    }

    /*
     * MEMBER-KEY POOL (foundation 2, AST-free op-data). A boxed member read
     * `base.member` (MemberV) needs the member's name (as a dict key AND an
     * interned uid), the optional-`?.` flag, and the carets member_read throws
     * with - all pulled out of the MemberExpr into a pool entry so the op is
     * a bare index (`Instr::a`), no `node`. Program-lifetime data, so the
     * interned uid pointer is stable; a serializing backend would re-intern by
     * name on load.
     */
    struct MemberKey {
        EvalValue memId;          /* the name as a dict key value */
        const UniqueId *memUid;   /* the interned name (struct slot / const) */
        bool optional;            /* `a?.b` short-circuits a none base */
        Loc mstart, mend;         /* the member-expr caret (most errors) */
        Loc bstart, bend;         /* the base caret ("Expected dict object") */
        /* Compile-baked field resolution (the 64_struct_create fix): when
         * the site's base was PROVEN a struct (MemberExpr::base_struct_def),
         * the field slot is a static fact - consumers use it behind a
         * def-identity check instead of the slot_of name scan. Serializable
         * like the other def-holding pools (a struct_defs-style pointer). */
        const StructTypeDef *bake_def = nullptr;
        int bake_slot = -1;
    };
    std::vector<MemberKey> member_keys;

    /*
     * BOXED-ARITH OP POOL (BinOpV / CmpV / CompoundV) - the model-flip
     * nativize-ops path. A boxed op's operand data (target + two Operands +
     * the arith/compare Op) can't fit in the SysV registers a JIT helper call
     * gets, and baking `&code[pc]` is unsafe (jit_compile_chunk rewrites the
     * code vector). So `build_boxed_ops` (codegen) copies the FINAL Instr data
     * (post-peephole) into this pool and stores the index in the op's OTHERWISE
     * UNUSED `target2`; the JIT bakes `&boxed_ops[target2]` (a pool buffer
     * address, stable across the chunk's std::move) and jit_boxed_* reads it.
     * The interpreter ignores `target2` for these ops (it reads target/a/b/aop
     * directly), so populating it is invisible to the tree-walker path.
     *
     * NOT SERIALIZED (a `.myv` v4 change): the pool is DERIVED - a pure
     * function of the final code + the loc side table - so the image stores
     * none of it and the loader calls `build_boxed_ops` (codegen.h), the very
     * function codegen uses, once a chunk is read. That saved 49 bytes per
     * entry (14% of a sample image) and, more importantly, keeps ONE
     * implementation: a hand-written reader could drift from the builder.
     */
    struct BoxedOp {
        int target;               /* dst frame slot */
        Op aop;                   /* the arith op (BinOpV/CompoundV) or the
                                   * compare op (CmpV) */
        Operand a;                /* left operand (unused by CompoundV) */
        Operand b;                /* right operand */
        /* The op's OWN caret (from the loc side table at build time). The
         * jit helpers stamp a conveyed throw with it, so the caret no
         * longer depends on the pc-keyed table - the re-raise DELETABILITY
         * requirement (a deleted run collapses every pc onto its
         * EnterNative, where a table lookup would be wrong). */
        Loc start, end;
        /* ...and a compound GLOBAL store's base caret (#85, from
         * base_locs): a global not bound yet marks its NAME, as the
         * tree-walker's read of it does; start/end when there is none */
        Loc bstart, bend;
    };
    std::vector<BoxedOp> boxed_ops;

    /*
     * CTOR PLAN POOL (StructCtorV, the 64_struct_create fix, 2026-07-26).
     * A POD construction whose args are all compile-proven scalars needs NO
     * runtime coercion/validation - the per-field action is a STATIC fact:
     * {byte offset, act} where act 0 = raw 8-byte int store (a bool arg's
     * payload is already 0/1), 1 = float store (the slot read promotes
     * int/bool exactly like read_float_slot), 2 = bool byte store. The
     * interpreted op runs a lean plan loop (no coerce_struct_field calls,
     * no EvalValue buffer); the JIT emits direct stores. A ctor with a
     * nested-struct field arg gets NO plan (b_dual_hi == -1 -> the generic
     * path). The def rides target2 (struct_defs) - serializable.
     */
    /* `src` = the ABSOLUTE frame slot the field value is read from: a
     * computed arg's run temp, or - the src_slot extension - a bare
     * resolved-LOCAL id arg's own slot (no staging MoveV). Direct-local
     * srcs are used only when EVERY arg is side-effect-free (a later
     * arg's `x++` would otherwise mutate the local before the ctor's
     * deferred read; the tree-walker snapshots at arg position). */
    struct CtorPlanField { int32_t off; int32_t src; uint8_t act; };
    struct CtorPlan { std::vector<CtorPlanField> f; };
    std::vector<CtorPlan> ctor_plans;

    /*
     * CHECKED-INC-DEC SITE POOL (IncDecElemCheckedV / IncDecMemberCheckedV).
     * The dual error carets a one-loc-per-pc side table can't hold: `lstart/
     * lend` = the SUBSCRIPT/MEMBER child's caret (a subscript-internal
     * KeyNotFound/OOB, a member KeyNotFound), `istart/iend` = the INC-DEC
     * expr's own caret (its NotLValue / const / TypeError), `bstart/bend`
     * = the BASE's caret (the member form's "Expected dict object", which
     * the tree-walker's member read marks on the base; v28 - it used the
     * member caret). The member form also carries the member key (`memId`
     * the name as a dict-key value, `memUid` the interned name; elem leaves
     * them empty/null). Indexed by
     * `Instr::b` (an immediate) - O(1), no node, fully serializable (Locs +
     * a string key + a re-internable name).
     */
    struct IncDecSite {
        Loc lstart, lend;              /* the subscript/member child's caret */
        Loc istart, iend;              /* the whole inc-dec expr's caret */
        Loc bstart, bend;              /* the base's caret */
        EvalValue memId;               /* member form: the name as a dict key */
        const UniqueId *memUid = nullptr;   /* member form: interned name */
    };
    std::vector<IncDecSite> incdec_sites;

    /*
     * LVALUE-CHAIN STEP POOL (StoreLValueChainV). One entry per general nested
     * store `base.step1.step2... = v` mixing MEMBER and SUBSCRIPT steps (a
     * pure-subscript chain keeps StoreElem2V/StoreElemChainV). Each step is a
     * member (`operand` = a member_keys pool index) or a subscript (`operand` =
     * the frame temp holding the pre-evaluated key). Inside-out (base -> final).
     */
    struct ChainStep {
        bool is_member;
        int32_t operand;   /* member: member_keys idx; subscript: key temp reg */
        Loc lstart, lend;  /* this step's NODE loc - a throw AT this step (OOB /
                            * KeyNotFound / NotLValue) uses it, byte-identical to
                            * the tree-walker's per-node stamp (the final step's
                            * node is the whole lvalue). */
    };
    std::vector<std::vector<ChainStep>> chain_steps;

    /*
     * INC-DEC CHAIN POOL (IncDecChainV). One entry per general inc-dec value
     * form: the lvalue's steps (same shape as chain_steps - a subscript key is
     * a pre-evaluated frame temp, so a side-effecting index runs once), the
     * TIER (`tier2` = the inferencer proved the lvalue int/float, so the
     * compound-store semantics apply; else the dyn checked semantics), the
     * prefix/postfix flag, and the carets: `id_*` = the
     * whole inc-dec expr (its NotLValue/const/TypeError in tier 3),
     * `k*` = the final subscript's INDEX node (the "Expected integer as
     * subscript" caret in flat_store_core). Fully serializable (Locs, ints,
     * member_keys indexes, temp regs).
     */
    struct IncDecChain {
        std::vector<ChainStep> steps;  /* inside-out; >= 1 */
        bool tier2 = false;            /* lvalue proven int/float */
        bool is_prefix = false;
        Loc id_start, id_end;          /* the inc-dec expr's caret */
        Loc kstart, kend;              /* the final subscript index's caret */
    };
    std::vector<IncDecChain> incdec_chains;

    /*
     * PER-STEP LOCS for a pure-subscript nested store (StoreElem2V /
     * StoreElemChainV). One entry per op, INSIDE-OUT (matching the keys): each
     * pair is a subscript node's caret. A throw AT step k (an intermediate OOB /
     * KeyNotFound, or the final store) uses step k's loc - byte-identical to the
     * tree-walker's per-node stamp (the outer op's single side-table loc was an
     * off-by-a-few-cols imprecision for an INTERMEDIATE throw).
     */
    std::vector<std::vector<std::pair<Loc, Loc>>> chain_locs;

    /*
     * CATCH-TYPE POOL (P8). One entry per `catch (A, B, ...)` clause with a type
     * list: the interned type NAMES a catch clause matches the in-flight
     * exception's name against (a user struct-type name or a built-in error
     * name). A catch-all clause (`catch`/`catch (e)`) has no entry (the clause
     * carries -1). Strings, so serializable as-is.
     */
    std::vector<std::vector<std::string>> catch_types;
    /*
     * Per catch_types entry, what vm_catch_match compares. `def` is
     * question 25's struct IDENTITY: the struct the name resolved to
     * where the clause is written (it catches that struct only), null for
     * a built-in exception's name or a name an open world (the REPL)
     * could not resolve - PRIMARY data, stored in a .myv as a struct
     * index. `uid` (the name interned, #74 inc 3's pointer compare) and
     * `builtin` (is_catchable_ex_name: such a name matches no struct;
     * read for a null def only) are DERIVED from the name, so a load
     * rebuilds them.
     */
    struct CatchKey {
        const UniqueId *uid = nullptr;
        const StructTypeDef *def = nullptr;
        bool builtin = false;
    };
    std::vector<std::vector<CatchKey>> catch_keys;

    /*
     * Baked const array/dict/struct literals (LoadLiteralObjV). The op reads
     * entry here and calls eval_literal_obj (immutable share vs a fresh mutable
     * clone) - AST-free, no LiteralObj node at run time. The value is already
     * in the storage its destination's type gives it (the compiler rebuilt
     * it), so no array hint rides along.
     */
    struct LiteralObjEntry {
        EvalValue value;
        bool immutable;
    };
    std::vector<LiteralObjEntry> literal_objs;

    /* Function DESCRIPTORS for MakeClosureV (the FuncDescriptor of each
     * `func[..]` expression / named decl) - the serializable runtime identity
     * (funcdesc.h), NOT an AST node. The Instr carries the index. */
    std::vector<const FuncDescriptor *> closure_defs;

    /* Struct type descriptors for StructCtorV (the StructTypeDef* of each
     * standalone `P(..)` construction). Program-lifetime AST-owned pointers,
     * indexed by the Instr. */
    std::vector<const StructTypeDef *> struct_defs;

    /* BOXED-struct-ctor pool for StructCtorBoxedV: the constructed def plus the
     * per-arg carets a field coerce throws with (a dyn-laundered wrong value).
     * The def pointer is AST-owned/program-lifetime (re-bindable by name on
     * load); the ArgLocs are pure data - so this pool is serializable. */
    struct BoxedCtor {
        const StructTypeDef *def;
        std::vector<ArgLoc> arg_locs;   /* provided args [0, nargs) */
        /* #49: an argument may misfit a container / box field's declared
         * element types (CallExpr::fit_args) - the fields are checked */
        bool fit = true;
    };
    std::vector<BoxedCtor> boxed_ctors;

    /* #49: the FIT-CHECK pool for CheckFitV (target2): each entry the
     * place's type as a run-time annotation, which place it is and its
     * name, for the message. Pure data (myv: the TypeAnnot codec). The JIT
     * bakes an entry's address, so nothing appends after codegen. */
    std::vector<FitSpec> fit_specs;

    /* Q2 (plans/typed-containers.md): the CTYPE POOL - the type a container
     * made by a MakeArrayV / MakeDictV / MapFilterV is made with (an
     * interned TypeAnnot, structtype.h). The op names it by a REF in
     * target2 (0: untyped, else the index + 1 - see each op). Primary data
     * (myv: the TypeAnnot codec). */
    std::vector<const TypeAnnot *> ctypes;
    const TypeAnnot *ctype_ref(unsigned ref) const
    {
        return ref ? ctypes[ref - 1] : nullptr;
    }

    /* THE CAST POOL (plans/cast.md): the type each CastV converts to (an
     * interned, COMPLETE TypeAnnot - any kind, `?` included), indexed by
     * the op's target2. Primary data (myv: the TypeAnnot codec). */
    std::vector<const TypeAnnot *> cast_types;

    /* EMPLACE-STRUCT SITE POOL (EmplaceStruct: `append(struct_arr, Ctor(..))`).
     * Everything vm_emplace_struct needed from the node: the ctor's POD def
     * (AST-owned/program-lifetime, re-bindable by name on load like
     * struct_defs), the CONTAINER arg's caret (the NotLValue / Expected-array
     * / const errors), the ctor's per-FIELD coerce carets, and the callee
     * name (disasm / a serializer). The whole-args caret (the handler's
     * catch) rides the loc side table. Indexed by the kind-packed `Instr::a`
     * (`kind | idx << 2`), so the op is AST-free. */
    struct EmplaceSite {
        const StructTypeDef *def;
        const UniqueId *bname;           /* append / push (the callee name) */
        Loc a0_start, a0_end;            /* the container arg's caret */
        std::vector<ArgLoc> field_locs;  /* the ctor's per-field carets */
        /* Q2: the append goes through `dyn` - the built value is checked
         * against the array's own type (Construct::ct_store) */
        bool ct_store = false;
    };
    std::vector<EmplaceSite> emplace_sites;

    /* Always-throw sites for ThrowRuntimeV (`Instr::target` indexes this): the
     * runtime exception an always-throwing construct raises, as pure data — the
     * kind, the caret, and (for an undefined name) the interned name. Fully
     * serializable (the `name` re-interns from its string). */
    enum class ThrowKind : unsigned char {
        undefined_var,      /* UndefinedVariableEx(name, loc) */
        not_lvalue,         /* NotLValueEx(loc) */
        bad_args,           /* InvalidNumberOfArgsEx(loc) - a wrong-arity
                             * AST-builtin call that throws BEFORE its args
                             * evaluate (defined(a,b)) */
    };
    struct ThrowSite {
        ThrowKind kind;
        Loc start, end;
        const UniqueId *name = nullptr;   /* undefined_var only */
    };
    std::vector<ThrowSite> throws;

    /* Target frame slots for each MultiUnpackV (`a, b, c = <rvalue>`), in
     * order, with -1 for a `_` placeholder. `Instr::target` indexes this. Pure
     * data (ints) - serializable. */
    std::vector<std::vector<int32_t>> unpack_targets;

    /* Per-target numeric-coerce kinds for a TYPED MultiUnpackV destructure
     * (`int a; float b; a, b = src` - R5): 0 = none, 1 = int, 2 = float,
     * parallel to the unpack_targets entry. A PLAIN multi-assign coerces each
     * stored element/spread value via coerce_to_decl_type (the widen /
     * dyn-narrowing throw, caret = the Expr14 span from the loc side table);
     * a COMPOUND does NOT coerce (op==assign only, like the single-var
     * store - measured). `Instr::b` (an immediate) indexes this; absent
     * (`!b.is_lit`) == no typed targets. Pure data - serializable. */
    std::vector<std::vector<unsigned char>> unpack_coerce;

    /*
     * BUILTIN-CALL POOL (AST-free builtin dispatch). A value-ABI builtin call
     * (CallBuiltinV) needs only its Builtin (the baked func pointers) and the
     * AST-free ArgLocs data - the whole-args caret, the per-arg carets, and the
     * array-repr hint - all pulled out of the DirectBuiltinCallExpr into a pool
     * entry, so the op is a bare index (`Instr::target2`), holding NO `node`.
     * The Builtin's function pointer is resolve-at-load like struct_defs (a
     * serializer stores the builtin's registered name/id and re-binds on load);
     * everything else is pure data. This is what makes a read-only builtin
     * call fully serializable.
     */
    struct BuiltinCall {
        Builtin builtin;              /* the baked func_v (+ func_lv) pointers */
        const UniqueId *name;         /* the builtin's name (disasm; a serializer
                                       * re-binds the func ptr from it on load) */
        Loc start, end;               /* the whole-args caret (arity/generic) */
        ArrHint arr_hint;             /* the array-repr hint (range/array/…) */
        const TypeAnnot *ctype = nullptr;   /* Q2: Construct::ctype */
        bool ct_store = false;        /* Q2: Construct::ct_store */
        bool ct_src = false;          /* hole 1: Construct::ct_src */
        std::vector<ArgLoc> args;     /* per-arg carets, [0, n) */
        const UniqueId *member = nullptr;  /* CallBuiltinLVMember: arg0's field
                                            * name `append(s.f, x)` (else null) */
        /* #32: CallBuiltinLVMember's CHAIN form (`member` null): arg0 is
         * the base walked through these steps to the location the builtin
         * works on (vm_chain_walk, each struct it enters owned) - a chain
         * deeper than one step, or a member of a base not proven a struct.
         * A subscript step's key is a frame temp; a member step indexes
         * member_keys. */
        std::vector<ChainStep> steps;
    };
    std::vector<BuiltinCall> builtin_calls;

    /* Build the AST-free ArgLocs a func_v takes, from pool entry `idx`. Read on
     * the CallBuiltinV hot path (cheap: two Locs + two pointers, no copy). */
    ArgLocs arglocs_at(int idx) const
    {
        const BuiltinCall &bc = builtin_calls[static_cast<size_t>(idx)];
        ArgLocs al;
        al.start = bc.start;
        al.end = bc.end;
        al.args = bc.args.data();
        al.nargs = bc.args.size();   /* total arg count (a func_lv reads this) */
        al.arr_hint = bc.arr_hint;
        al.ctype = bc.ctype;
        al.ct_store = bc.ct_store;
        al.ct_src = bc.ct_src;
        return al;
    }

    /*
     * INDIRECT-CALL SITE POOL (CallValueGenericV, F1 step 2). The ArgLocs
     * data (whole-args caret + per-arg carets + arr_hint) PLUS arg0's LVALUE
     * DESCRIPTOR — the by-ref encoding: how the dispatch re-derives arg0's
     * LValue* when the runtime callee turns out func_lv (a mutating builtin),
     * exactly like CallBuiltinLV/LVElem/LVMember form theirs. `a0_form`:
     *   none   - arg0 is not an lvalue shape (a call/literal/arith - its
     *            VALUE is in run[0]; a func_lv callee gets a null target ->
     *            NotLValueEx, like the tree-walker's non-LValue* raw value);
     *   slot   - a slotted id (a0_kind 0 loc/1 gbl/2 cap/3 builtin; a0_slot);
     *            run[0] is left to the dispatch (an UNDEFINED global
     *            surfaces at the consumer - bind/adapter - as the
     *            tree-walker's raw UndefinedId does);
     *   elem   - base[idx]: a0_kind/a0_slot = the base, a0_operand = the
     *            RESERVED index temp; run[0] holds the element VALUE (filled
     *            by an ordinary SubscriptV at arg0's position - OOB/key
     *            throws in order); the re-derive repeats the subscript
     *            (idempotent; a between-args container mutation makes it
     *            throw where the tree-walker's stale LValue* is UB - safer);
     *   member - base.member: a0_operand = the member_keys pool idx; run[0]
     *            via MemberV;
     *   undef  - an unresolved name (a0_name): value-consumers throw
     *            UndefinedVariableEx at the consumer, func_lv gets null.
     * Pure data + a re-internable name - serializable.
     */
    struct CallSite {
        Loc start, end;                  /* the whole-args caret */
        std::vector<ArgLoc> args;        /* per-arg carets */
        ArrHint arr_hint = ArrHint::dflt;
        const TypeAnnot *ctype = nullptr;   /* Q2: Construct::ctype */
        bool ct_store = false;              /* Q2: Construct::ct_store */
        /* `chain` (#32): a deeper access chain rooted at a variable -
         * `o.i.a`, `m[0][1]` - re-derived through a0_steps (its keys are
         * frame temps the arg0 compile filled) */
        enum class A0 : unsigned char { none, slot, elem, member, undef,
                                        chain };
        A0 a0_form = A0::none;
        unsigned char a0_kind = 0;       /* 0 loc / 1 gbl / 2 cap / 3 builtin */
        int32_t a0_slot = -1;            /* the id/base slot */
        int32_t a0_operand = -1;         /* elem: index temp; member: key idx */
        const UniqueId *a0_name = nullptr;   /* undef: the name */
        std::vector<ChainStep> a0_steps; /* chain: base -> arg0 */
    };
    std::vector<CallSite> call_sites;

    ArgLocs call_arglocs_at(int idx) const
    {
        const CallSite &cs = call_sites[static_cast<size_t>(idx)];
        ArgLocs al;
        al.start = cs.start;
        al.end = cs.end;
        al.args = cs.args.data();
        al.nargs = cs.args.size();
        al.arr_hint = cs.arr_hint;
        al.ctype = cs.ctype;
        al.ct_store = cs.ct_store;
        return al;
    }

#ifdef INT_TESTS
    /*
     * #107 P4, the VM state checker's proven-type half: per PARAMETER
     * slot, what the descriptor promises it holds - 0 nothing, 1 an
     * int, 2 a float, +4 when `none` is also legal (an `opt` param).
     * Stamped by both drivers (vm_precompile_all, the loader) from the
     * descriptor keying the chunk; LAST in the struct, so no field the
     * JIT bakes an offset of moves in an INT build.
     */
    std::vector<unsigned char> int_param_kinds;
#endif
#ifdef TESTS
    /*
     * The G1 reach probe's leaf verdict (vm.cpp norec_body_is_leaf), -1
     * until computed. It used to live in a process-wide map KEYED BY THE
     * Chunk*, which outlived the chunks: a freed chunk's address reused by
     * a new one returned the old chunk's answer - address-dependent, so it
     * showed only on Windows (a test of the classifier went vacuous there
     * and passed on Linux). Kept ON the chunk, it dies with it. LAST in
     * the struct, so no offset the JIT bakes moves.
     */
    mutable signed char norec_leaf_memo = -1;
#endif
};

/* SPDX-License-Identifier: BSD-2-Clause */

#include "eval.h"
#include "inttest.h"
#include "vm.h"    /* VmInvoker - the prepared callback invoker */
#include "vminvoke.h"  /* ...and its inline test() hot path (#84) */
#include "bitops.h"
#include "hashing.h"
#include "cyclewalk.h"   /* the cycle guard: print / == / hash terminate */
#include "poolalloc.h"
#include "env.h"      /* env_get - shared by builtins/io.cpp.h (tmpdir) */

#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "evaltypes.cpp.h"
#include "types/int.cpp.h"
#include "types/bool.cpp.h"
#include "types/str.cpp.h"
#include "types/func.cpp.h"
#include "types/arr.cpp.h"
#include "types/exception.cpp.h"
#include "types/float.cpp.h"
#include "types/dict.cpp.h"
#include "types/struct.cpp.h"
#include "types/box.cpp.h"

/* Build the AST-free ArgLocs a func_v/func_lv takes, from an ExprList. Defined
 * below (after the type tables), forward-declared here so a builtin's custom
 * tree-walker `func` (append_tw / sort_arr / reverse_arr) can build one to hand
 * to the shared, now-ArgLocs core. */
static inline ArgLocs build_arglocs(ExprList *exprList, ArgLoc *locbuf, size_t n);

/* The target of an in-place builtin (append, pop, insert, sort, ...): its
 * first argument's LValue - or, when that argument is a VALUE (a call
 * result, a literal), `hold` holding it, so the builtin works on the value
 * as `{ var t = f(); append(t, x); }` does (README, *Storing through a
 * value*; the VM holds it in a temp). An UNDEFINED name (the REPL's open
 * world; a script refuses it at compile time) is the name's error, at the
 * argument - as `zz[0] = 1` and `zz += 1` report it - not a NotLValueEx
 * about a value that does not exist. */
static inline LValue *lv_builtin_target(EvalValue &a0, LValue &hold,
                                        const Construct *arg0)
{
    if (a0.is<LValue *>())
        return a0.get<LValue *>();
    if (a0.is<UndefinedId>())
        throw UndefinedVariableEx(a0.get<UndefinedId>().id, arg0->start,
                                  arg0->end);
    hold = LValue(std::move(a0), false);
    return &hold;
}

#include "builtins/str.cpp.h"
#include "builtins/io.cpp.h"
#include "builtins/num.cpp.h"
#include "builtins/arr.cpp.h"
#include "builtins/dict.cpp.h"
#include "builtins/generic.cpp.h"
#include "builtins/reflect.cpp.h"
#include "builtins/inttest.cpp.h"

#include <cmath>
#include <limits>
#include "lowmem.h"

static const std::array<SharedStr, Type::t_count> TypeNames =
{
    string("none"),
    string(),
    string(),
    string("int"),
    string("builtin"),
    string("float"),
    string("bool"),
    string("struct_type"),
    string("str"),
    string("func"),
    string("array"),
    string("exception"),
    string("dict"),
    string("struct"),
    string("box"),
};

/* The run-time type name of a value (`int`, `array`, ...) - eval.h */
std::string runtime_type_name(const EvalValue &v)
{
    return std::string(TypeNames[v.get_type()->t].get_view());
}

#include "types/fit.cpp.h"
#include "types/cast.cpp.h"

EvalValue builtin_exit(EvalContext *ctx, const ArgLocs *exprList,
                       const EvalValue *args, size_t n)
{
    if (n != 1)
        throw InvalidNumberOfArgsEx(exprList->start, exprList->end);

    const ArgLoc *arg = exprList->arg(0);
    const EvalValue &e = args[0];

    if (!e.is<int_type>())
        throw TypeErrorEx("Expected integer", arg->start, arg->end);

    /* #107 P4: an exit() leaves main's state alive - not a leak */
    ML_INT_ONLY(int_census_exiting();)
    exit(static_cast<int>(e.get<int_type>()));
}

/*
 * Build a flat (non-recursive) `Type` reflection object from a runtime VALUE -
 * the -nti fallback for type()/decltype() (no inference, so no static type to
 * bake; the normal path folds a recursive Type at compile time instead).
 */
/* The bare kind of a runtime value (kindstr, Type.kind): its TypeE name,
 * except that a CLASS instance is a "class", not a "struct" - the name
 * the inferencer's fold gives it (static_type_kind_string). */
static EvalValue runtime_kind_name(const EvalValue &v)
{
    if (v.is<intrusive_ptr<StructObject>>()) {
        const StructObject &o = *v.get_ref<intrusive_ptr<StructObject>>();
        if (o.boxed)
            return EvalValue(SharedStr(std::string("box")));
        if (o.def->is_class)
            return EvalValue(SharedStr(std::string("class")));
    }
    return EvalValue(TypeNames[v.get_type()->t]);
}

static EvalValue make_runtime_type_value(const EvalValue &v)
{
    StructTypeDef *td = const_cast<StructTypeDef *>(native_struct_type_def());
    auto obj = make_intrusive<StructObject>(td);
    obj->fields.emplace_back(runtime_kind_name(v), false);
    obj->fields.emplace_back(EvalValue(SharedStr(reflect_typeof(v))), false);
    obj->fields.emplace_back(EvalValue(false), false);   /* nullable */
    obj->fields.emplace_back(EvalValue(), false);         /* elem (none) */
    obj->fields.emplace_back(EvalValue(), false);         /* key  (none) */
    obj->fields.emplace_back(EvalValue(), false);         /* val  (none) */
    return EvalValue(intrusive_ptr<StructObject>(obj));
}

/*
 * type(x) / decltype(v): a `Type` reflection OBJECT (native composite) of x's
 * runtime / v's static type - `.kind`, `.name`, `.nullable`, and the recursive
 * `.elem` / `.key` / `.val`. The inferencer PRE-GENERATES the object at compile
 * time (a baked const LiteralObj) and these hand it back; the body below runs
 * only under -nti, building a flat Type from the runtime value.
 */
/*
 * NOTE: a FOLDED type query never reaches these `func` bodies - both engines
 * elide it (return the baked args[0]): the VM at codegen, the tree-walker in
 * CallExpr/DirectBuiltinCallExpr::do_eval (keyed on CallExpr::tq_folded). So
 * these run ONLY for a NON-folded query (a `dyn`/Unknown-typed arg, or -nti),
 * where they build the type from the runtime VALUE - identical to the func_v
 * forms. (A node-based `dynamic_cast<Literal...>` "is it folded?" check would be
 * WRONG here: a user's own `typestr("hi")` arg is also a literal, so under -nti
 * it must still report "str", not "hi".)
 */
EvalValue builtin_type(EvalContext *ctx, ExprList *exprList)
{
    if (exprList->elems.size() != 1)
        throw InvalidNumberOfArgsEx(exprList->start, exprList->end);
    return make_runtime_type_value(RValue(exprList->elems[0]->eval(ctx)));
}

EvalValue builtin_decltype(EvalContext *ctx, ExprList *exprList)
{
    if (exprList->elems.size() != 1)
        throw InvalidNumberOfArgsEx(exprList->start, exprList->end);
    return make_runtime_type_value(RValue(exprList->elems[0]->eval(ctx)));
}

/*
 * typestr(x) / kindstr(x): the static type of x as a string - the full
 * structural form ("array<int>", "Point", "int?") and the bare kind ("array",
 * "int", "struct"). Compile-time type QUERIES with an UNEVALUATED operand: the
 * inferencer folds the call to a string literal of x's static type (the arg is
 * never evaluated). These bodies run only under -nti (no inference), where they
 * fall back to the value's runtime type. (Defined here, after TypeNames, so the
 * kindstr fallback can use it; reflect_typeof comes from reflect.cpp.h above.)
 */
EvalValue builtin_typestr(EvalContext *ctx, ExprList *exprList)
{
    if (exprList->elems.size() != 1)
        throw InvalidNumberOfArgsEx(exprList->start, exprList->end);
    return SharedStr(reflect_typeof(RValue(exprList->elems[0]->eval(ctx))));
}

EvalValue builtin_kindstr(EvalContext *ctx, ExprList *exprList)
{
    if (exprList->elems.size() != 1)
        throw InvalidNumberOfArgsEx(exprList->start, exprList->end);
    return runtime_kind_name(RValue(exprList->elems[0]->eval(ctx)));
}

/*
 * Value-ABI (func_v) forms of the four type queries, for the VM's CallBuiltinV.
 * The VM only reaches these for a NON-FOLDED query (the FOLDED case is elided at
 * codegen to a plain constant - the baked literal - so it never becomes a call
 * there). So these always build from the runtime VALUE - the exact NON-folded
 * branch of the func bodies above (make_runtime_type_value / reflect_typeof /
 * TypeNames), keeping the two engines byte-identical on the differential. The
 * ExprList is passed for arity/locs only; args[0] is the pre-evaluated value.
 */
EvalValue builtin_type_v(EvalContext *, const ArgLocs *el, const EvalValue *args,
                         size_t n)
{
    if (n != 1)
        throw InvalidNumberOfArgsEx(el->start, el->end);
    return make_runtime_type_value(args[0]);
}
EvalValue builtin_decltype_v(EvalContext *, const ArgLocs *el, const EvalValue *args,
                             size_t n)
{
    if (n != 1)
        throw InvalidNumberOfArgsEx(el->start, el->end);
    return make_runtime_type_value(args[0]);
}
EvalValue builtin_typestr_v(EvalContext *, const ArgLocs *el, const EvalValue *args,
                            size_t n)
{
    if (n != 1)
        throw InvalidNumberOfArgsEx(el->start, el->end);
    return SharedStr(reflect_typeof(args[0]));
}
EvalValue builtin_kindstr_v(EvalContext *, const ArgLocs *el, const EvalValue *args,
                            size_t n)
{
    if (n != 1)
        throw InvalidNumberOfArgsEx(el->start, el->end);
    return runtime_kind_name(args[0]);
}

/*
 * #96: the singletons are placed in the LOW-ADDRESS ARENA when one is
 * available (see lowmem.h), so the JIT can write a type tag with a
 * sign-extended `imm32` instead of keeping it in a pinned register.
 * `ml_lowmem_new` falls back to plain `new` wherever the arena is not -
 * Darwin, Windows, a non-x86-64 host, or simply a failed MAP_32BIT -
 * and nothing but the JIT's choice of ENCODING depends on which
 * happened. Identity is unchanged: these are the same one-per-kind
 * objects, still never destroyed.
 */
const std::array<Type *, Type::t_count> AllTypes =
{
    /* Trivial types */
    ml_lowmem_new<TypeNone>(),
    /* internal types: not visible from outside */
    ml_lowmem_new<Type>(Type::t_lval),
    ml_lowmem_new<Type>(Type::t_undefid),
    ml_lowmem_new<TypeInt>(),
    ml_lowmem_new<TypeBuiltin>(),
    ml_lowmem_new<TypeFloat>(),
    ml_lowmem_new<TypeBool>(),
    ml_lowmem_new<TypeStructType>(),

    /* Non-trivial types */
    ml_lowmem_new<TypeStr>(),
    ml_lowmem_new<TypeFunc>(),
    ml_lowmem_new<TypeArr>(),
    ml_lowmem_new<TypeException>(),
    ml_lowmem_new<TypeDict>(),
    ml_lowmem_new<TypeStruct>(),
    ml_lowmem_new<TypeBox>(),
};


/*
 * NOTE[1]: these definitions *MUST FOLLOW* the definition of `AllTypes`
 * simply because the creation of LValue's contents does a lookup
 * in AllTypes.
 *
 * NOTE[2]: (( ... )) used to initialize empty_*_actual to avoid syntactic
 * ambiguity with function declaration.
 */

static const SharedStr empty_str_actual((string()));
static const SharedArrayObj empty_arr_actual((std::vector<LValue>()));

const EvalValue empty_str(SharedStr(empty_str_actual, 0, 0));
const EvalValue empty_arr(SharedArrayObj(empty_arr_actual, 0, 0));
const EvalValue none;
const EvalValue *g_arr_sum_copy = nullptr;   /* eval.h, ArrSumScope */

std::set<UniqueId, UniqueId::Comparator> UniqueId::unique_set;

/* ---------- The unordered_map NODE POOL (poolalloc.h; H2 v2) ----------
 * Single-threaded per-size-class free lists over chunked arenas. The
 * arenas are PROGRAM-LIFETIME by design (a freed node is immediately
 * reusable by any dict / pure cache; nothing returns to malloc) -
 * g_pool_blocks keeps them reachable so leak checkers report
 * still-reachable, not lost. Teardown-order-safe: pool_free_one during
 * static destruction touches only the POD free-list heads + block
 * memory (the blocks are never freed). Compiled to pass-through under
 * ASan (see poolalloc.h - reuse would mask a node use-after-free). */
/* The pool STATE (the fast paths are inline in poolalloc.h - #74; the
 * classes: 16..256 bytes, #6 raised from 160: FuncObject is ~176-200). */
PoolFreeNode *g_pool_free[ML_POOL_NCLASSES];

namespace {

constexpr size_t POOL_BLOCK_BYTES = 4096;
std::vector<void *> g_pool_blocks;        /* leak-checker visibility */

} /* anon namespace */

/* The COLD tiers behind the inline fast paths: the arena refill for an
 * empty class freelist, and the plain-heap fallback for an out-of-range
 * size (the inline path never reaches here for a warm class). */
void *pool_alloc_slow(size_t size)
{
    const size_t cls = (size + ML_POOL_CLASS_STEP - 1) / ML_POOL_CLASS_STEP;

    if (cls == 0 || cls > ML_POOL_NCLASSES)
        return ::operator new(size);      /* out-of-range: plain heap */

    PoolFreeNode *&head = g_pool_free[cls - 1];

    if (!head) {
        const size_t csz = cls * ML_POOL_CLASS_STEP;
        const size_t count = POOL_BLOCK_BYTES / csz;
        char *block = static_cast<char *>(::operator new(count * csz));
        g_pool_blocks.push_back(block);
        for (size_t i = 0; i < count; i++) {
            auto *n = reinterpret_cast<PoolFreeNode *>(block + i * csz);
            n->next = head;
            head = n;
        }
    }

    PoolFreeNode *n = head;
    head = n->next;
    return n;
}

void pool_free_slow(void *p, size_t size) noexcept
{
    ::operator delete(p);                 /* out-of-range only */
}

inline auto make_const_builtin(const char *name, decltype(Builtin::func) f)
{
    return make_pair(UniqueId::get(name), LValue(Builtin{f}, true));
}

/*
 * A const, read-only-foldable builtin whose arg0 is an LVALUE (sort/reverse):
 * `f` is the tree-walker / const-eval form (eval's arg0 itself), `flv` the VM's
 * CallBuiltinLV form (handed arg0's slot LValue*). Both share a core so the two
 * engines behave identically; it stays const so a const-array sort still folds
 * at parse time. Unlike make_builtin_lv, `func` is NOT the generic adapter (it
 * would pass a null target for a non-lvalue arg0, which sort/reverse accept).
 */
inline auto make_const_builtin_lv(const char *name, decltype(Builtin::func) f,
                                  decltype(Builtin::func_lv) flv)
{
    Builtin b{f};        /* the custom func (value-or-lvalue arg0) */
    b.func_lv = flv;     /* the VM's lvalue form */
    b.kind = Builtin::Kind::lvalue;
    b.arg0_value_ok = true;   /* see Builtin::arg0_value_ok */
    return make_pair(UniqueId::get(name), LValue(b, true));
}

/* map/filter: the ExprList `func` serves the DIRECT form (which validates
 * arg0 is a function BEFORE evaluating arg1 - the tested order); the KIND
 * tag lets an INDIRECT (dyn-callee) call dispatch EAGER-ARGS to the shared
 * vm_map_filter core (dispatch_builtin_values) - the F1 step 2 rule. */
inline auto make_const_builtin_mf(const char *name, decltype(Builtin::func) f,
                                  bool is_filter)
{
    Builtin b{f};
    b.kind = is_filter ? Builtin::Kind::filter : Builtin::Kind::map;
    return make_pair(UniqueId::get(name), LValue(b, true));
}

inline auto make_const_builtin(const char *name, float_type val)
{
    return make_pair(UniqueId::get(name), LValue(val, true));
}

inline auto make_builtin(const char *name, decltype(Builtin::func) f)
{
    return make_pair(UniqueId::get(name), LValue(Builtin{f}, false));
}

/*
 * The DEV-ONLY builtin category (see eval.h): registers a runtime builtin like
 * make_builtin AND records its interned name in g_dev_builtin_ids - the single
 * source of truth for is_dev_builtin(). Such a builtin inherently needs the AST
 * (e.g. show() decompiles it), so it is reserved to the dev harnesses (REPL /
 * tests); a script call to it is a compile-time error (inferencer). Defined
 * BEFORE the `builtins` map so g_dev_builtin_ids is initialized first (its
 * static-init runs top-down in this TU) when make_dev_builtin populates it.
 */
static std::set<const UniqueId *> g_dev_builtin_ids;
inline auto make_dev_builtin(const char *name, decltype(Builtin::func) f)
{
    const UniqueId *uid = UniqueId::get(name);
    g_dev_builtin_ids.insert(uid);
    Builtin b{f};
    b.kind = Builtin::Kind::lazy;   /* node-dependent (decompiles the AST) */
    return make_pair(uid, LValue(b, false));
}
bool is_dev_builtin(const UniqueId *uid)
{
    return g_dev_builtin_ids.count(uid) != 0;
}
bool g_dev_builtins_allowed = false;

/*
 * The INTRUSIVE-TEST builtins (#107): registered only in an INT_TESTS build,
 * and recorded here so the builtin TABLE puts them AFTER every other builtin
 * (build_builtin_table_once). Sorting them in among the rest by name would
 * shift the slot index of every builtin named after them, so an INT build
 * would emit different bytecode - and an INT build may not decide anything
 * differently (plans/intrusive-tests.md, section 2).
 */
static std::set<const UniqueId *> g_int_builtin_ids;

/*
 * The LAZY-ARG builtin category (see eval.h): a builtin whose argument is
 * NOT evaluated - a NODE property (`defined`'s UndefinedId probe,
 * `isconst`/`isconstdecl`'s `is_const` flag) that a runtime VALUE can never
 * reproduce, so an INDIRECT call through a dyn value cannot be honored
 * AST-free. The inferencer (reject_dev_builtins) makes a script VALUE-use of
 * such a name a compile error - the callee position stays the one legal use.
 * (The REPL keeps the AST, so it allows the indirect form - the `show`
 * precedent; gated by the same g_dev_builtins_allowed.) NOTE the type
 * queries (type/decltype/typestr/kindstr) are NOT lazy - they are dual-ABI
 * (func_v builds from the runtime value), so they stay usable as values.
 */
static std::set<const UniqueId *> g_lazy_builtin_ids;
template <typename P>
static inline P mark_lazy_builtin(P p)
{
    g_lazy_builtin_ids.insert(p.first);
    Builtin b = p.second.get().template get<Builtin>();
    b.kind = Builtin::Kind::lazy;
    return make_pair(p.first, LValue(b, p.second.is_const_var()));
}
bool is_lazy_builtin(const UniqueId *uid)
{
    return g_lazy_builtin_ids.count(uid) != 0;
}

/*
 * A builtin with a CUSTOM tree-walker `func` AND a value-ABI `func_v` (for the
 * VM's CallBuiltinV) - the two are DIFFERENT implementations, unlike
 * make_builtin_v (where `func` is a generic adapter over `func_v`). Used by the
 * type queries: the `func` distinguishes a folded arg (return it) from a runtime
 * one (build from it) via the NODE, while `func_v` always builds from the value
 * (the VM only reaches it non-folded - the folded case is elided at codegen).
 */
inline auto make_builtin_customv(const char *name, decltype(Builtin::func) f,
                                 decltype(Builtin::func_v) fv)
{
    Builtin b{f};
    b.func_v = fv;
    return make_pair(UniqueId::get(name), LValue(b, false));
}

/*
 * Build the AST-FREE ArgLocs a func_v now takes, from the tree-walker's real
 * ExprList: the whole-args caret + the array-repr hint, and each arg's caret
 * into `locbuf` (caller-provided, [0, n)). The VM builds the same struct from a
 * serializable Chunk pool - so a builtin's carets are identical in both engines
 * with no AST pointer in the value-ABI signature.
 */
static inline ArgLocs
build_arglocs(ExprList *exprList, ArgLoc *locbuf, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        locbuf[i].start = exprList->elems[i]->start;
        locbuf[i].end = exprList->elems[i]->end;
    }
    ArgLocs al;
    al.start = exprList->start;
    al.end = exprList->end;
    al.args = locbuf;
    al.nargs = n;
    al.arr_hint = exprList->arr_hint;
    al.ctype = exprList->ctype;
    al.ct_store = exprList->ct_store;
    al.ct_src = exprList->ct_src;
    return al;
}

/*
 * Cold n>8 path for the adapter below: heap-allocate the arg buffer.
 * ML_NOINLINE and NON-template (fv is a runtime arg) so the hot adapter body
 * carries no std::vector ctor/dtor - that overhead, paid on every
 * migrated-builtin call, measurably taxes the tree-walker.
 */
static ML_NOINLINE EvalValue
builtin_v_adapter_big(decltype(Builtin::func_v) fv, EvalContext *ctx,
                      ExprList *exprList)
{
    const size_t n = exprList->elems.size();
    std::vector<EvalValue> heapbuf(n);
    for (size_t i = 0; i < n; i++)
        heapbuf[i] = RValue(exprList->elems[i]->eval(ctx));
    std::vector<ArgLoc> locbuf(n);
    ArgLocs al = build_arglocs(exprList, locbuf.data(), n);
    return fv(ctx, &al, heapbuf.data(), n);
}

/*
 * The generic tree-walker adapter for a VALUE-ABI builtin (Builtin::func_v):
 * evaluate the unevaluated args into a buffer, then call the value form. So a
 * migrated builtin has ONE implementation, reached by the tree-walker through
 * this adapter and by the VM (CallBuiltinV) directly with pre-evaluated args.
 * A stack buffer covers the common small-arity call (NO vector on the path);
 * only a big (>8-arg) variadic call heap-allocates, via the cold helper above.
 */
template <decltype(Builtin::func_v) FV>
EvalValue builtin_v_adapter(EvalContext *ctx, ExprList *exprList)
{
    const size_t n = exprList->elems.size();
    if (n > 8)
        return builtin_v_adapter_big(FV, ctx, exprList);
    EvalValue stackbuf[8];
    for (size_t i = 0; i < n; i++)
        stackbuf[i] = RValue(exprList->elems[i]->eval(ctx));
    ArgLoc locbuf[8];
    ArgLocs al = build_arglocs(exprList, locbuf, n);
    return FV(ctx, &al, stackbuf, n);
}

/*
 * Q2 (plans/typed-containers.md): a builtin that BUILDS a container gives
 * it the type the compiler stamped on the call (ArgLocs::ctype, the args
 * list's Construct::ctype; null when nothing was stamped). One wrapper per
 * ABI around the registered function, so every engine's call of it - the
 * tree-walker's adapters, the VM's ops, the JIT's helpers - stamps alike.
 */
template <decltype(Builtin::func_v) FV>
EvalValue ctyped_v(EvalContext *ctx, const ArgLocs *al, const EvalValue *args,
                   size_t n)
{
    EvalValue r = FV(ctx, al, args, n);
    stamp_ctype(r, al->ctype);
    return r;
}

/* hole 1: a builder whose source the compiler saw only through `dyn`
 * (ArgLocs::ct_src) takes its type from that source (ctype_from_src);
 * any other call, the stamped one (ctyped_v) */
template <decltype(Builtin::func_v) FV, CtSrc W>
EvalValue ctyped_src_v(EvalContext *ctx, const ArgLocs *al,
                       const EvalValue *args, size_t n)
{
    EvalValue r = FV(ctx, al, args, n);
    stamp_ctype(r, al->ct_src && n >= 1 ? ctype_from_src(W, args[0])
                                        : al->ctype);
    return r;
}

template <decltype(Builtin::func_lv) FLV>
EvalValue ctyped_lv(EvalContext *ctx, const ArgLocs *al, LValue *target,
                    const EvalValue *rest, size_t n)
{
    EvalValue r = FLV(ctx, al, target, rest, n);
    stamp_ctype(r, al->ctype);
    return r;
}

template <decltype(Builtin::func) F>
EvalValue ctyped_tw(EvalContext *ctx, ExprList *exprList)
{
    EvalValue r = F(ctx, exprList);
    stamp_ctype(r, exprList->ctype);
    return r;
}

template <decltype(Builtin::func_v) FV>
inline auto make_const_builtin_v(const char *name)
{
    return make_pair(UniqueId::get(name),
                     LValue(Builtin{builtin_v_adapter<FV>, FV}, true));
}

template <decltype(Builtin::func_v) FV>
inline auto make_builtin_v(const char *name)
{
    return make_pair(UniqueId::get(name),
                     LValue(Builtin{builtin_v_adapter<FV>, FV}, false));
}

template <decltype(Builtin::func_v) FV>
inline auto make_int_builtin(const char *name)
{
    g_int_builtin_ids.insert(UniqueId::get(name));
    return make_builtin_v<FV>(name);
}

/*
 * The tree-walker adapter for a MUTATING (lvalue-arg0) builtin: evaluate arg0
 * to an lvalue (NOT RValue - keep the LValue* the builtin needs to mutate the
 * caller's storage) and hand it over; the builtin self-evaluates its remaining
 * args. Registered as `func`, so the tree-walker + const-eval reach the same
 * impl as the VM's CallBuiltinLV. A VALUE arg0 is held (lv_builtin_target),
 * an undefined name is its UndefinedVariableEx; with no arg0 the target is
 * null and the builtin raises the arity error.
 */
template <decltype(Builtin::func_lv) FLV>
EvalValue builtin_lv_adapter(EvalContext *ctx, ExprList *exprList)
{
    LValue *target = nullptr;
    LValue hold;
    if (!exprList->elems.empty()) {
        EvalValue a0 = store_base_value(ctx, exprList->elems[0].get(), hold);
        target = lv_builtin_target(a0, hold, exprList->elems[0].get());
    }
    /* NO-VALUE-ARG form (pop/intptr - both 1-arg): no rest; the builtin uses
     * arg0 (target) + the ArgLocs carets/arity only (no self-eval of a node). */
    const size_t n = exprList->elems.size();
    ArgLoc locbuf[4];
    ArgLocs al = build_arglocs(exprList, locbuf, n < 4 ? n : 4);
    return FLV(ctx, &al, target, nullptr, 0);
}

/* #49: an argument an in-place builtin stores (append's value, insert's
 * key and value) checked against the container's declared type where it
 * may misfit (ExprList::arg_fit) - the VM's CheckFitV on its run slot */
static inline void lv_arg_fit(const ExprList *el, size_t i,
                              const EvalValue &v)
{
    if (const FitSpec *f = el->fit_of(i))
        check_fit_loc(v, *f, el->elems[i]->start, el->elems[i]->end);
}

/* Cold >8-rest path for the REST-NATIVE lvalue adapter (heap arg buffer). */
static ML_NOINLINE EvalValue
builtin_lv_v_adapter_big(decltype(Builtin::func_lv) flv, EvalContext *ctx,
                         ExprList *exprList, LValue *target, size_t n_rest)
{
    std::vector<EvalValue> heapbuf(n_rest);
    for (size_t i = 0; i < n_rest; i++) {
        heapbuf[i] = literal_widen(RValue(exprList->elems[i + 1]->eval(ctx)),
                                   exprList->widen_of(i + 1));
        lv_arg_fit(exprList, i + 1, heapbuf[i]);
    }
    std::vector<ArgLoc> locbuf(exprList->elems.size());
    ArgLocs al = build_arglocs(exprList, locbuf.data(), locbuf.size());
    return flv(ctx, &al, target, heapbuf.data(), n_rest);
}

/*
 * REST-NATIVE lvalue adapter (insert/erase): arg0 -> LValue* target as above,
 * PLUS the `rest` args - the TAIL ARGS BY VALUE (args 1..n, everything after
 * the arg0 lvalue) - pre-evaluated by VALUE into a buffer, so the builtin has
 * ZERO node->eval. Both engines reach it - the tree-walker as the builtin's
 * `func`, the VM as CallBuiltinLV (which forms the same rest run in registers).
 * arg0 is evaluated first (a pure slot reference), then the rest, matching the
 * old self-eval order.
 */
template <decltype(Builtin::func_lv) FLV>
EvalValue builtin_lv_v_adapter(EvalContext *ctx, ExprList *exprList)
{
    LValue *target = nullptr;
    LValue hold;
    if (!exprList->elems.empty()) {
        EvalValue a0 = store_base_value(ctx, exprList->elems[0].get(), hold);
        target = lv_builtin_target(a0, hold, exprList->elems[0].get());
    }
    const size_t total = exprList->elems.size();
    const size_t n_rest = total ? total - 1 : 0;
    if (n_rest > 8)
        return builtin_lv_v_adapter_big(FLV, ctx, exprList, target, n_rest);
    EvalValue stackbuf[8];
    for (size_t i = 0; i < n_rest; i++) {
        stackbuf[i] = literal_widen(RValue(exprList->elems[i + 1]->eval(ctx)),
                                    exprList->widen_of(i + 1));
        lv_arg_fit(exprList, i + 1, stackbuf[i]);
    }
    ArgLoc locbuf[8];
    ArgLocs al = build_arglocs(exprList, locbuf, total < 8 ? total : 8);
    return FLV(ctx, &al, target, stackbuf, n_rest);
}

template <decltype(Builtin::func_lv) FLV>
inline auto make_builtin_lv(const char *name)
{
    Builtin b{builtin_lv_adapter<FLV>};   /* func set; the union is zeroed */
    b.func_lv = FLV;                      /* the mutating-form pointer */
    b.kind = Builtin::Kind::lvalue;
    return make_pair(UniqueId::get(name), LValue(b, false));
}

/* The DEV-ONLY twin of make_builtin_lv (refcount): the same lvalue ABI on
 * both engines, plus the name recorded in g_dev_builtin_ids so a SCRIPT
 * call is a compile-time error - the instrument is for the harnesses. */
template <decltype(Builtin::func_lv) FLV>
inline auto make_dev_builtin_lv(const char *name)
{
    auto p = make_builtin_lv<FLV>(name);
    g_dev_builtin_ids.insert(p.first);
    return p;
}

/* Custom-func mutating registration (append/push): NON-const analogue of
 * make_const_builtin_lv. `f` is a CUSTOM tree-walker `func` (not the generic
 * adapter) - append/push need it so construct-in-place (which needs the ctor
 * NODE) lives there, letting `flv` be REST-NATIVE (value from `rest`, no node).
 * Both engines share the append logic: the tree-walker via `f`, the VM via the
 * rest-native `flv` (CallBuiltinLV). */
inline auto make_builtin_lv_custom(const char *name, decltype(Builtin::func) f,
                                   decltype(Builtin::func_lv) flv)
{
    Builtin b{f};
    b.func_lv = flv;
    b.kind = Builtin::Kind::lvalue;
    return make_pair(UniqueId::get(name), LValue(b, false));
}

/* Rest-native registration (insert/erase): the `rest` args - the TAIL ARGS BY
 * VALUE (args 1..n, everything after the arg0 lvalue) - are pre-evaluated.
 * DirectBuiltinCallExpr::lvalue_rest_native must be set for these so the VM's
 * CallBuiltinLV forms the rest run too (see resolver.cpp). */
template <decltype(Builtin::func_lv) FLV>
inline auto make_builtin_lv_v(const char *name)
{
    Builtin b{builtin_lv_v_adapter<FLV>};
    b.func_lv = FLV;
    b.kind = Builtin::Kind::lvalue;
    return make_pair(UniqueId::get(name), LValue(b, false));
}

const EvalContext::SymbolsType EvalContext::const_builtins =
{
    /* Generic builtins */
    mark_lazy_builtin(make_const_builtin("defined", builtin_defined)),
    make_const_builtin_v<builtin_len>("len"),
    make_const_builtin_v<builtin_str>("str"),
    make_const_builtin_v<builtin_int>("int"),
    make_const_builtin_v<builtin_float>("float"),
    make_const_builtin_v<ctyped_v<builtin_clone>>("clone"),
    make_const_builtin_v<builtin_hash>("hash"),

    /* Array or container builtins */
    make_const_builtin_v<ctyped_v<builtin_make_array>>("make_array"),
    make_const_builtin_v<builtin_top>("top"),
    make_const_builtin_v<ctyped_v<builtin_range>>("range"),
    make_const_builtin_v<builtin_find>("find"),
    make_const_builtin_lv("sort", ctyped_tw<builtin_sort>,
                          ctyped_lv<builtin_sort_lv>),
    make_const_builtin_lv("rev_sort", ctyped_tw<builtin_rev_sort>,
                          ctyped_lv<builtin_rev_sort_lv>),
    make_const_builtin_lv("reverse", ctyped_tw<builtin_reverse>,
                          ctyped_lv<builtin_reverse_lv>),
    make_const_builtin_v<builtin_sum>("sum"),
    make_const_builtin_mf("map", ctyped_tw<builtin_map>, false),
    make_const_builtin_mf("filter", ctyped_tw<builtin_filter>, true),

    /* Dictionary builtins */
    make_const_builtin_v<ctyped_src_v<builtin_keys, CtSrc::keys>>("keys"),
    make_const_builtin_v<ctyped_src_v<builtin_values, CtSrc::values>>(
        "values"),
    make_const_builtin_v<ctyped_v<builtin_kvpairs>>("kvpairs"),
    make_const_builtin_v<ctyped_src_v<builtin_dict, CtSrc::dict>>("dict"),
    make_const_builtin_v<ctyped_v<builtin_make_dict>>("make_dict"),
    make_const_builtin_v<builtin_get>("get"),         /* dict lookup -> opt V */
    make_const_builtin_v<builtin_get_throw>("get!"),  /* lookup or throw -> V */

    /* String builtins */
    make_const_builtin_v<ctyped_v<builtin_split>>("split"),
    make_const_builtin_v<builtin_join>("join"),
    make_const_builtin_v<builtin_ord>("ord"),
    make_const_builtin_v<builtin_chr>("chr"),
    make_const_builtin_v<ctyped_v<builtin_splitlines>>("splitlines"),
    make_const_builtin_v<builtin_lpad>("lpad"),
    make_const_builtin_v<builtin_rpad>("rpad"),
    make_const_builtin_v<builtin_lstrip>("lstrip"),
    make_const_builtin_v<builtin_rstrip>("rstrip"),
    make_const_builtin_v<builtin_strip>("strip"),
    make_const_builtin_v<builtin_startswith>("startswith"),
    make_const_builtin_v<builtin_endswith>("endswith"),

    /* Numeric builtins */
    make_const_builtin_v<builtin_abs>("abs"),
    make_const_builtin_v<builtin_min>("min"),
    make_const_builtin_v<builtin_max>("max"),
    make_const_builtin_v<builtin_exp>("exp"),
    make_const_builtin_v<builtin_exp2>("exp2"),
    make_const_builtin_v<builtin_log>("log"),
    make_const_builtin_v<builtin_log2>("log2"),
    make_const_builtin_v<builtin_log10>("log10"),
    make_const_builtin_v<builtin_sqrt>("sqrt"),
    make_const_builtin_v<builtin_cbrt>("cbrt"),
    make_const_builtin_v<builtin_pow>("pow"),
    make_const_builtin_v<builtin_sin>("sin"),
    make_const_builtin_v<builtin_cos>("cos"),
    make_const_builtin_v<builtin_tan>("tan"),
    make_const_builtin_v<builtin_asin>("asin"),
    make_const_builtin_v<builtin_acos>("acos"),
    make_const_builtin_v<builtin_atan>("atan"),
    make_const_builtin_v<builtin_ceil>("ceil"),
    make_const_builtin_v<builtin_floor>("floor"),
    make_const_builtin_v<builtin_trunc>("trunc"),
    make_const_builtin_v<builtin_isinf>("isinf"),
    make_const_builtin_v<builtin_isfinite>("isfinite"),
    make_const_builtin_v<builtin_isnormal>("isnormal"),
    make_const_builtin_v<builtin_isnan>("isnan"),
    make_const_builtin_v<builtin_round>("round"),

    /* Numeric constants */
    make_const_builtin("math_e", M_E), /* e */
    make_const_builtin("math_log2e", M_LOG2E), /* log_2 e */
    make_const_builtin("math_log10e", M_LOG10E), /* log_10 e */
    make_const_builtin("math_ln2", M_LN2), /* log_e 2 */
    make_const_builtin("math_ln10", M_LN10), /* log_e 10 */
    make_const_builtin("math_pi", M_PI), /* pi */
    make_const_builtin("math_pi2", M_PI_2), /* pi/2 */
    make_const_builtin("math_pi4", M_PI_4), /* pi/4 */
    make_const_builtin("math_1_pi", M_1_PI), /* 1/pi */
    make_const_builtin("math_2_pi", M_2_PI), /* 2/pi */
    make_const_builtin("math_2_sqrt_pi", M_2_SQRTPI), /* 2/sqrt(pi) */
    make_const_builtin("math_sqrt2", M_SQRT2), /* sqrt(2) */
    make_const_builtin("math_1_sqrt2", M_SQRT1_2), /* 1/sqrt(2) */
    make_const_builtin("nan", NAN), /* Not a Number */
    make_const_builtin("inf", INFINITY), /* Infinity */
    make_const_builtin("eps", std::numeric_limits<float_type>::epsilon()),
};

EvalContext::SymbolsType EvalContext::builtins =
{
    /* Misc builtins */
    make_builtin_v<builtin_assert>("assert"),
    make_builtin_v<builtin_exit>("exit"),
    make_builtin_v<builtin_runtime>("runtime"), /* optimization barrier */
    /* #131/#133 step 6: the TDZ pair's runtime half - `defined` asks whether
     * the name EXISTS, `isbound` whether its declaration has RUN. Lazy (the
     * argument is never evaluated - reading an unbound global is the very
     * error this lets a script avoid). */
    mark_lazy_builtin(make_builtin("isbound", builtin_isbound)),
    mark_lazy_builtin(make_builtin("isconst", builtin_isconst)),
    mark_lazy_builtin(make_builtin("isconstdecl", builtin_isconstdecl)),
    make_builtin_v<builtin_ispure>("ispure"),
    make_builtin_v<builtin_ispuredecl>("ispuredecl"),
    make_builtin_lv<builtin_intptr>("intptr"),
    make_builtin_v<builtin_array_storage>("array_storage"),

    /* Compile-time type queries (folded by the inferencer; the runtime body is
     * a -nti fallback). decltype(var) takes a variable; typestr/kindstr take an
     * expression - the full structural string vs the bare kind. */
    make_builtin_customv("type", builtin_type, builtin_type_v),
    make_builtin_customv("decltype", builtin_decltype, builtin_decltype_v),
    make_builtin_customv("typestr", builtin_typestr, builtin_typestr_v),
    make_builtin_customv("kindstr", builtin_kindstr, builtin_kindstr_v),

    /* Runtime reflection (see builtins/reflect.cpp.h) */
    make_builtin_v<ctyped_v<builtin_globals>>("globals"),
    make_builtin_v<builtin_signature>("signature"),
    make_builtin_v<builtin_layout>("layout"),
    make_builtin_v<ctyped_v<builtin_specializations>>("specializations"),
    /* show() is a DEV-ONLY builtin (it decompiles the AST): available in the
     * REPL / tests, a compile-time error in a script (use :show at the REPL). */
    make_dev_builtin("show", builtin_show),
    /* refcount() is DEV-ONLY too: the use_count of a reference, in place */
    make_dev_builtin_lv<builtin_refcount>("refcount"),
#ifdef INT_TESTS
    /* The intrusive-test builtins (builtins/inttest.cpp.h) - INT builds only */
    make_int_builtin<builtin_int_hits>("int_hits"),
    make_int_builtin<ctyped_v<builtin_int_events>>("int_events"),
    make_int_builtin<builtin_int_live>("int_live"),
    make_int_builtin<builtin_int_ctype>("int_ctype"),
#endif

    /* Diagnostic tracing (see trace.h) */
    make_builtin_v<builtin_trace>("trace"),
    make_builtin_v<builtin_traceoff>("traceoff"),
    make_builtin_v<builtin_tracing>("tracing"),
    /* array() is non-const: it never folds to a baked literal, so array(N) is
     * always a runtime call (uniform const/runtime type-driven fill) and a huge
     * array(1000000) isn't baked into the AST. */
    make_builtin_v<ctyped_v<builtin_array>>("array"),

    /* Array builtins. append/push: a CUSTOM tree-walker func (append_tw, for
     * construct-in-place) + the rest-native func_lv core (builtin_append). */
    make_builtin_lv_custom("append", append_tw, builtin_append),
    make_builtin_lv_custom("push", append_tw, builtin_append),
    make_builtin_lv<builtin_pop>("pop"),

    /* Generic-container builtins */
    make_builtin_lv_v<builtin_erase>("erase"),
    make_builtin_lv_v<builtin_insert>("insert"),
    /* deep mutable copy */
    make_builtin_v<ctyped_v<builtin_deepclone>>("deepclone"),
    make_builtin_v<builtin_box>("box"),     /* a reference to a value */

    /* Numeric builtins */
    make_builtin_v<builtin_rand>("rand"),
    make_builtin_v<builtin_randf>("randf"),

    /* I/O builtins */
    make_builtin_v<builtin_print>("print"),
    make_builtin_v<builtin_readln>("readln"),
    make_builtin_v<builtin_writeln>("writeln"),
    make_builtin_v<builtin_read>("read"),
    make_builtin_v<builtin_write>("write"),
    make_builtin_v<ctyped_v<builtin_readlines>>("readlines"),
    make_builtin_v<builtin_writelines>("writelines"),
    make_builtin_v<builtin_remove>("remove"),
    make_builtin_v<builtin_tmpdir>("tmpdir"),
};

/*
 * The program-wide builtin table (see eval.h): a flat vector of every builtin's
 * value for O(1) SymKind::builtin access, plus a name->index map for the
 * resolver. Built once, lazily, on first lookup - by which time both builtin
 * maps are fully static-initialized. const_builtins are added first so that on
 * the (non-existent today) chance a name is in both, the const one wins -
 * matching the runtime root map, whose std::map::insert keeps the const entry.
 * Every entry is forced is_const, so an `aBuiltin = x` assignment to an
 * unshadowed builtin raises CannotRebindBuiltinEx and the shared table can't be
 * mutated (it outlives any one program, e.g. across -rt tests).
 */
static std::vector<LValue> g_builtin_slots;
static std::vector<const UniqueId *> g_builtin_names;   /* slot -> name */
/* Per slot: did this builtin come from const_builtins? A const-eval context
 * (AutoConst / the inliner's refold) must see ONLY const builtins - mirroring
 * the const EvalContext, which loads only const_builtins - so a runtime-builtin
 * call there stays unfoldable (those passes rely on the resulting "undefined"
 * to keep it a runtime call). See Identifier::do_eval. */
static std::vector<char> g_builtin_is_const;
static std::unordered_map<const UniqueId *, int> g_builtin_index;

static void
build_builtin_table_once()
{
    if (!g_builtin_index.empty())
        return;

    const auto add = [](const UniqueId *uid, const LValue &lv, bool is_const) {
        if (g_builtin_index.count(uid))
            return;
        g_builtin_index[uid] = static_cast<int>(g_builtin_slots.size());
        g_builtin_slots.emplace_back(lv.get(), /*is_const=*/true);
        g_builtin_names.push_back(uid);
        g_builtin_is_const.push_back(is_const ? 1 : 0);
    };

    /* NAME order, NOT map order: SymbolsType is keyed by the interned
     * UniqueId POINTER, whose values differ per process - so a pointer-
     * ordered table would give a builtin a DIFFERENT slot index in the
     * compiling process than in the loading one, and a `.myv`'s baked
     * SymKind::builtin slots would resolve to the WRONG builtin
     * (plans/archived/myv-serializer.md). Sorting by name makes the table a
     * deterministic function of the builtin SET; the image additionally
     * carries a fingerprint of that set and refuses a mismatch. */
    std::vector<std::pair<const UniqueId *, bool>> all;
    for (const auto &kv : EvalContext::const_builtins)
        all.push_back({ kv.first, true });
    for (const auto &kv : EvalContext::builtins)
        all.push_back({ kv.first, false });
    std::sort(all.begin(), all.end(),
              [](const std::pair<const UniqueId *, bool> &a,
                 const std::pair<const UniqueId *, bool> &b) {
                  /* the intrusive-test builtins last (see
                   * g_int_builtin_ids), so they move no other slot */
                  const bool ia = g_int_builtin_ids.count(a.first) != 0;
                  const bool ib = g_int_builtin_ids.count(b.first) != 0;
                  if (ia != ib)
                      return ib;
                  return a.first->val < b.first->val;
              });
    for (const auto &e : all) {
        const auto &m = e.second ? EvalContext::const_builtins
                                 : EvalContext::builtins;
        add(e.first, m.find(e.first)->second, e.second);
    }
}

/* A fingerprint of the BUILTIN SET (count + a name hash), stored in a .myv
 * and checked at load: a file compiled by a binary with a different builtin
 * set has stale slot indices, and is refused with "recompile from source"
 * instead of silently calling the wrong builtin. */
uint64_t builtin_set_fingerprint()
{
    build_builtin_table_once();
    uint64_t h = 1469598103934665603ull;             /* FNV-1a basis */
    for (const UniqueId *u : g_builtin_names)
        for (char c : u->val) {
            h ^= static_cast<unsigned char>(c);
            h *= 1099511628211ull;
        }
    h ^= g_builtin_names.size();
    return h;
}

int
builtin_slot_index(const UniqueId *uid)
{
    build_builtin_table_once();
    const auto it = g_builtin_index.find(uid);
    return it != g_builtin_index.end() ? it->second : -1;
}

#if ML_UNTRUSTED_CHECKS
/*
 * #137 tier 2 (provenance). FALSE for bytecode this process just compiled -
 * which is every run except one that loaded a `.myv`. myv_read sets it, and
 * nothing clears it: once an untrusted image is in the program, the checks
 * stay on for the rest of the run.
 */
bool g_untrusted_bytecode = false;

/* An InternalErrorEx: uncatchable by script (a corrupt image is not a
 * condition a program can handle) but a normal exception to the driver, so
 * it RENDERS and exits instead of aborting. */
void ml_untrusted_fail(const char *what)
{
    throw InternalErrorEx(intern_msg("corrupt bytecode image (" 
                                     + std::string(what) + ")"));
}
#endif

LValue &
builtin_slot(int index)
{
    return g_builtin_slots[index];
}

/* #137: the table's size - what a baked SymKind::builtin slot index must be
 * below. Builds the table first, so an early caller (a `.myv` load happens
 * before any script resolution) does not read an empty one. */
size_t
builtin_slot_count()
{
    build_builtin_table_once();
    return g_builtin_slots.size();
}

/* The registered NAME of a builtin-table slot (works for any entry -
 * a Builtin function OR a value like `argv`, which find_builtin_name
 * cannot resolve). For the disassembler's `load.builtin` annotation. */
std::string_view
builtin_slot_name(int index)
{
    build_builtin_table_once();
    if (index >= 0 && static_cast<size_t>(index) < g_builtin_names.size())
        return g_builtin_names[index]->val;
    return "?";
}

/* True for a slot holding an INTRUSIVE-TEST builtin (#107) - the group the
 * table sorts after every other builtin. Always false outside INT_TESTS. */
bool builtin_slot_is_int(int index)
{
    build_builtin_table_once();
    return index >= 0 && static_cast<size_t>(index) < g_builtin_names.size()
        && g_int_builtin_ids.count(g_builtin_names[index]) != 0;
}

bool
builtin_is_const(int index)
{
    return g_builtin_is_const[index] != 0;
}

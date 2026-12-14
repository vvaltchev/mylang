/* SPDX-License-Identifier: BSD-2-Clause */

#pragma once

#include "defs.h"
#include "evalvalue.h"
#include "parser.h"
#include "uniqueid.h"
#include "structtype.h"
#include "funcdesc.h"
#include "reflect.h"        /* reflect_decl_annot (sync_params) */

enum pFlags : unsigned {

    pNone           = 1 << 0,
    pInDecl         = 1 << 1,
    pInConstDecl    = 1 << 2,
    pInLoop         = 1 << 3,
    pInStmt         = 1 << 4,
    pInFuncBody     = 1 << 5,
    pInCatchBody    = 1 << 6,
    pInOptDecl      = 1 << 7,   /* `var opt`/`const opt`: declared nullable */
    pInDynDecl      = 1 << 8,   /* `var dyn`/`const dyn`: declared dynamic */
};

enum class ConstructType {

    /* TRANSITIONAL sentinel: every concrete node class stamps a real
     * tag (the Construct ctor ML_CHECKs it), so `other` is
     * constructible by NO shipped class - a new class that forgets
     * its tag fails -rt on its first construction, by name. That is
     * the net that keeps the tag-switch walkers (#102) exhaustive:
     * a switch over this enum with no default is forced by
     * -Werror=switch to classify every kind. */
    other,

    /* childless */
    nop, brk, cont, rethrow,

    /* literals */
    lit_int, lit_bool, lit_float, lit_none, lit_str, lit_arr,
    lit_obj, lit_dict_kv, lit_dict,

    id, idlist, expr_list, block,

    /* the SingleChildConstruct family - CONTIGUOUS (is_single_ct) */
    expr01, inlined_call, throw_stmt,

    /* the MultiOpConstruct family - CONTIGUOUS (is_multiop_ct) */
    expr02, expr03, expr04, expr05, expr06, expr07, expr08, expr09,
    expr10, expr11, expr12,

    /* the CallExpr family: ONE tag - the subclasses (Direct/Cached/
     * DirectBuiltin) add no walked children, so the walkers treat
     * them by the base layout; non-walker code still dynamic_casts
     * for the subclass identity */
    call,

    typed_scalar, expr14, if_stmt, ret, while_stmt, func_decl,
    struct_decl, subscript, slice, try_catch, foreach_stmt, member,
    incdec, ternary, coalesce, for_stmt, for_range,
    deref,      /* `*b`: the value a box holds (DerefExpr) */
    cast,       /* `cast<T>(x)` (CastExpr, plans/cast.md) */
};

/* Null-safe tag read: null -> `other`, which no real node carries
 * (the ctor ML_CHECKs it) - so `ctag(e) == ConstructType::x` is
 * exactly `dynamic_cast<X *>(e) != nullptr` for a leaf class,
 * including the null-operand case. The #102 ladder conversions
 * rely on this (a dynamic_cast of null is null; a raw ct read of
 * null would crash). */
class Construct;
class FuncDeclStmt;   /* CallExpr::callee_fn - defined below */
static inline ConstructType ctag(const Construct *c);

/* the contiguous-family queries (the bytecode.h range pattern) */
static inline bool is_multiop_ct(ConstructType c)
{
    return c >= ConstructType::expr02 && c <= ConstructType::expr12;
}
static inline bool is_single_ct(ConstructType c)
{
    return c >= ConstructType::expr01 && c <= ConstructType::throw_stmt;
}

/*
 * Static-type hint stamped on an expression node by the type inferencer
 * (inferencer.cpp) when its value is statically a non-null int or float. The
 * specializer (specialize_types) uses it to rewrite hot scalar nodes into
 * TypedScalarExpr and to drive typed-condition fast paths. `none` means "not a
 * known non-null scalar" (the default; treated dynamically).
 */
enum class TypeHint : unsigned char { none, i, f };

/*
 * Representation hint for an array-producing node (a literal, a folded
 * LiteralObj, or the args of a range()/array()/make_array() call), stamped by
 * the inferencer from the DESTINATION's inferred type so the array is built in
 * its final representation at creation - no runtime promotion. `dflt` =
 * value-driven (build flat iff the elements are homogeneous int/float). See
 * plans/archived/type-driven-specialization.md.
 */
enum class ArrHint : unsigned char {
    dflt, general, flat_i, flat_f, flat_b, flat_s,
    flat_c      /* array<C> of a class C: references (Storage::objs) */
};

/* #97 CB3: the flat result kind map/filter may build, from the call's
 * ArrHint - 1 int, 2 float, 3 bool, 0 none (general). Only an EXPLICIT
 * flat hint counts: the destination was proven that array type, so no
 * later store can be refused an element a general result accepted. The
 * VM carries it in MapFilterV's target2 bits 1-2. */
inline int map_filter_flat_hint(ArrHint h)
{
    return h == ArrHint::flat_i ? 1 : h == ArrHint::flat_f ? 2
         : h == ArrHint::flat_b ? 3 : 0;
}

/* DeclType / SymKind / ResolvedSym / FuncDescriptor moved to funcdesc.h (the
 * serializable runtime function descriptor lives outside the AST headers'
 * node classes - see plans/archived/vm-ast-free-runtime.md). */

struct InlineCtx;

class Construct {

public:
    const char *const name;
    const ConstructType ct;     /* Purpose: avoid dynamic_cast in some cases */

    /*
     * A process-stable, monotonically-assigned identity. Unlike the node's
     * ADDRESS - which the allocator RECYCLES after free, the root of a whole
     * class of "stale pointer-keyed map" bugs (see CLAUDE.md "Invariants &
     * hazards") - node_id is never reused, so it is a safe stable identity for
     * debugging and for keying any map that outlives the node. A clone() gets a
     * FRESH id (it runs this constructor); copy_base_fields does NOT copy it.
     */
    static uint64_t next_node_id;
    const uint64_t node_id;

#ifdef RECYCLE_ALLOC
    /*
     * Adversarial test allocator (RECYCLE=1 builds only): a LIFO free-list that
     * hands a just-freed node's address straight back to the next same-size
     * allocation, so any "AST pointer used as a stable identity" bug manifests
     * DETERMINISTICALLY under -rt instead of depending on the host allocator's
     * luck. Defined in syntax.cpp. See CLAUDE.md "Invariants & hazards".
     */
    static void *operator new(std::size_t n);
    static void operator delete(void *p) noexcept;
#elif !defined(NDEBUG)
    /*
     * ASSERTS builds: track the LIVE node count and memset(0) every freed
     * node - the backing for the -vm AST-teardown proof (vm_ast_teardown:
     * after codegen the whole AST is destroyed, the count must hit ZERO, and
     * any residual pointer reads zeroed, freed memory). Defined in syntax.cpp.
     * See plans/archived/vm-ast-free-runtime.md. (RECYCLE has its own new/delete above,
     * which maintain the same counter + ASan-poison the freed node.)
     */
    static void *operator new(std::size_t n);
    static void operator delete(void *p, std::size_t n) noexcept;
#endif

    /* LIVE Construct count (ASSERTS/RECYCLE builds; always-defined so the
     * teardown code compiles everywhere). ++ in operator new, -- in delete. */
    static uint64_t live_nodes;

    bool is_const;
    Loc start;
    Loc end;

    /*
     * Set by the type inferencer when this expression is statically a non-null
     * int/float; consumed by the specializer and typed-condition fast paths.
     * Default `none`. Copied by copy_base_fields() so clones (the inliner)
     * preserve it.
     */
    TypeHint th = TypeHint::none;

    /*
     * ⛔ `th == i` DOES NOT MEAN "int" - IT ALSO MEANS BOOL. A bool is
     * evaluated through the int path on purpose (it promotes to 0/1, so
     * typed arithmetic over bools is unboxed exactly like int), and this
     * flag is how a consumer that needs the VALUE tells the two apart.
     *
     * It exists because the VM lost the distinction: compile_boxed_expr
     * lowered a th==i node through the typed int path on the stated
     * argument that the result "is a valid int EvalValue, so a boxed
     * consumer reads it fine" - true for an int, FALSE for a bool, which
     * then printed as 1/0 where the tree-walker printed true/false (a
     * RULE 2 divergence on `a[i]`, `p.b`, `d[k]` and a slice element).
     * Set by the inferencer wherever it stamps th==i for a Bool type;
     * copied by copy_base_fields() so clones keep it.
     */
    bool th_bool = false;

    /*
     * Set by the inferencer when this expression's static type is a VALUE
     * all the way down: a scalar, a string, `none`, or a struct whose
     * fields are values in turn. No other name can change what such a
     * value denotes - an array, a dict, a function and a `dyn` can each be
     * reached through a second name, and a write there is a write here.
     * The loop transforms (try_for_range, the slice hoist, LICM) read it
     * to decide whether a write through an UNRELATED name may change an
     * expression they want to evaluate once. Default false, the
     * conservative answer for a node nothing stamped. Copied by
     * copy_base_fields().
     */
    bool th_val = false;

    /*
     * #54, `-nc` only: the parser would have REPLACED this constant node by
     * a literal here, had folding been on (set by nc_eval_const). Read by
     * pExpr14's assignable-shape rule, so `const A = [1]; A[0] = 2;` is the
     * same compile error with and without folding. Parse-time only.
     */
    bool nc_folds = false;

    /*
     * #96: a constant expression holding a call to a USER function, which a
     * folding parse evaluates but does not replace while parsing - type
     * inference must see the call, as it does under `-nc`, or a parameter
     * the program joins over its call sites misses this one (and every
     * diagnostic about the call moves). `late_fold` is the literal the
     * parse computed; Inferencer::apply_late_folds swaps it in once the
     * program is typed, when its type is the one inference gave the node.
     * Null: no literal can stand for it, and the node runs. Parse and
     * inference time only; a clone carries both (a template instance
     * cloned from a body during inference folds the same way).
     * `late_fold_witness`: the literal only WITNESSES the value's type -
     * the parse would not have baked it (an array outside a declaration)
     * - so it decides whether an enclosing deferred node may fold
     * (late_fold_fits) and is never swapped in itself.
     */
    bool defer_fold = false;
    bool late_fold_witness = false;
    std::unique_ptr<Construct> late_fold;

    /*
     * Question 22 (maintainer, 2026-11-26): an expression whose value is
     * FIXED at compile time has the exact type of that value - a read of a
     * constant at a fixed index, key or bounds, a builtin call on fixed
     * data (README *Const evaluation*). The parser sets this on such a
     * node it leaves in the tree: a LiteralObj holding the value, set in
     * BOTH modes, so `-nc` types the node as the folding run types the
     * literal it folds to. type_of reads it; it is never swapped in and
     * never run. A clone carries it.
     */
    std::unique_ptr<Construct> fixed_val;

    /*
     * The parser PROVED this constant expression is not none: it is the
     * left side of a `??` the parser decided, which stands for the whole
     * `a ?? b` (README: the result is non-opt). Its own static type may
     * say `opt` - a `get()` / `find()` call kept as a node until
     * inference has typed it (#96) or under `-nc` - so type_of strips
     * that: `var n = get(D, "a") ?? 0` is an int, as it is when `D` is
     * not a constant. Set only for an expression of constants and
     * builtins (pValueIsTypingFree): a pure function's value may differ
     * at run time from the one the parser computed, and a none in a slot
     * typed int would be undefined behaviour. Copied by copy_base_fields
     * (a template instance is cloned before it is typed).
     */
    bool never_none = false;

    /*
     * #68: set on the ROOT of an inlined call's spliced body - the node
     * that stands where the call stood: that call's inlined-at element,
     * whose call_site / call_end span an error the enclosing operation
     * raises about this value carets (inline_operand_span). Set by the
     * AST inliner's expression engine; copied by copy_base_fields.
     */
    const InlineCtx *inline_call = nullptr;

    /*
     * Representation hint for an array-producing node, set by the inferencer
     * from the destination type so the array is built in its final
     * representation (type-driven creation, no promotion). On a CallExpr's args
     * ExprList for range()/array()/make_array(); on the node itself for an
     * array literal / folded LiteralObj. Default `dflt`. Copied by
     * copy_base_fields().
     */
    ArrHint arr_hint = ArrHint::dflt;
    /* The element struct type for ArrHint::flat_s (an empty array<Struct> needs
     * it, having no element to infer from). Copied by copy_base_fields. */
    const StructTypeDef *arr_hint_struct = nullptr;

    /*
     * Q2 (plans/typed-containers.md): the type a container made HERE is
     * made with - an interned array<T> / dict<K, V> (structtype.h), or
     * null (untyped). Set by the inferencer on a LiteralArray /
     * LiteralDict, and on a container-building builtin call's args
     * ExprList (read through ArgLocs::ctype). Copied by copy_base_fields.
     */
    const TypeAnnot *ctype = nullptr;

    /*
     * Q2 increment 2: a STORE the compiler could not check against its
     * container's own type - the place's static type is `dyn` or not yet
     * known (a store through a `dyn` name, into an array<dyn> element, a
     * template base's parameter): the store checks the value against the
     * type the container carries, at the write (ct_fit, eval.h). Set by
     * the inferencer on the lvalue node of such a store (a Subscript or a
     * MemberExpr) and on the args ExprList of such an append / push /
     * insert (read through ArgLocs::ct_store); codegen carries it as
     * Instr::ct_checked. Copied by copy_base_fields.
     */
    bool ct_store = false;

    /*
     * Hole 1 (plans/strict-container-types.md): a container-building
     * builtin whose SOURCE the compiler saw only through `dyn` - keys,
     * values or dict of a `dyn`, filter of one - takes its type from that
     * source at run time instead of a compile-time guess (ctype_from_src,
     * eval.h): a dynamic container, nullable exactly where its source's
     * part is (filter: the source's own type). Set by the inferencer on
     * the call's args ExprList (ctype is then null); read through
     * ArgLocs::ct_src. Copied by copy_base_fields.
     */
    bool ct_src = false;

    /*
     * Set on nodes spliced in by function inlining: the "inlined-at" chain used
     * to rebuild virtual backtrace frames for the (physically absent) inlined
     * call. Null for the vast majority of nodes; consulted only on the error
     * path (see Construct::eval / flush_inline_frames). No inliner sets it yet.
     */
    const InlineCtx *inline_ctx = nullptr;

    Construct(const char *name,
              bool is_const = false,
              ConstructType ct = ConstructType::other)
        : name(name)
        , ct(ct)
        , node_id(next_node_id++)
        , is_const(is_const)
        , start(Loc())
        , end(Loc())
    {
        /* #102: every concrete class must stamp a real tag - the
         * tag-switch walkers dispatch on it, and an `other` node
         * would silently walk as CHILDLESS (the hidden-occurrence
         * trap). A new class fails here on first construction. */
        ML_CHECK(ct != ConstructType::other);
    }

    bool is_nop() const { return ct == ConstructType::nop; }
    bool is_ret() const { return ct == ConstructType::ret; }
    bool is_idlist() const { return ct == ConstructType::idlist; }
    bool is_block() const { return ct == ConstructType::block; }
    bool is_id() const { return ct == ConstructType::id; }
    bool is_lit_int() const { return ct == ConstructType::lit_int; }
    bool is_subscript() const { return ct == ConstructType::subscript; }

    virtual ~Construct() = default;

    virtual EvalValue do_eval(EvalContext *ctx, bool rec = true) const {
        return none;
    }

    virtual void serialize(ostream &s, int level = 0) const = 0;
    virtual EvalValue eval(EvalContext *ctx, bool rec = true) const;

    /*
     * Typed (unboxed) evaluation, used by the M8 specializer. The default
     * implementations box through eval()/RValue (and so work for any node), so
     * a typed node may call eval_int()/eval_float() on an arbitrary child; the
     * specialized nodes override them to compute directly, avoiding num_bin_op
     * dispatch and intermediate EvalValue boxing. Only ever called on a node the
     * inferencer proved is int/float (a get<>() mismatch otherwise throws).
     */
    virtual int_type eval_int(EvalContext *ctx) const;
    virtual float_type eval_float(EvalContext *ctx) const;

    /*
     * Deep-clone this subtree: a faithful copy (children, locs, is_const,
     * inline_ctx, and any resolved/slot state). Pure virtual, so every concrete
     * node MUST implement it - a missing one is a compile error. Leaf clones
     * use clone_as() for children and copy_base_fields()/clone_ops_into()/
     * clone_elems_into() for the shared parts. Used by function inlining /
     * specialization to copy a callee body before splicing it.
     */
    virtual unique_ptr<Construct> clone() const = 0;

    /* Copy the shared base fields into `d`. Used by every clone() and by the
     * call-devirtualization swap (resolver.cpp), which moves a CallExpr's
     * children into a fresh DirectCallExpr. Public so that swap can use it. */
    void copy_base_fields(Construct &d) const {
        d.is_const = is_const;
        d.start = start;
        d.end = end;
        d.inline_ctx = inline_ctx;
        d.th = th;
        d.th_bool = th_bool;
        d.th_val = th_val;
        d.arr_hint = arr_hint;
        d.arr_hint_struct = arr_hint_struct;
        d.ctype = ctype;
        d.ct_store = ct_store;
        d.ct_src = ct_src;
        d.defer_fold = defer_fold;
        d.late_fold_witness = late_fold_witness;
        d.never_none = never_none;
        d.inline_call = inline_call;
        d.late_fold = late_fold ? late_fold->clone() : nullptr;
        d.fixed_val = fixed_val ? fixed_val->clone() : nullptr;
    }
};

static inline ConstructType ctag(const Construct *c)
{
    return c ? c->ct : ConstructType::other;
}

/*
 * Clone a child pointer, preserving its static type: c->clone() returns a
 * unique_ptr<Construct> whose dynamic type is exactly T, so the downcast is
 * safe. Null in -> null out.
 */
template <class T>
inline unique_ptr<T> clone_as(const unique_ptr<T> &c)
{
    return c ? unique_ptr<T>(static_cast<T *>(c->clone().release()))
             : nullptr;
}

class ChildlessConstruct : public Construct {

public:

    ChildlessConstruct(const char *name, ConstructType ct,
                       Loc start = Loc(), Loc end = Loc())
        : Construct(name, false, ct)
    {
        this->start = start;
        this->end = end;
    }

    void serialize(ostream &s, int level = 0) const override;
};

class SingleChildConstruct : public Construct {

public:
    unique_ptr<Construct> elem;

    SingleChildConstruct(const char *name, ConstructType ct)
        : Construct(name, false, ct) { }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override {
        return elem->do_eval(ctx);
    }

    void serialize(ostream &s, int level = 0) const override;
};

class MultiOpConstruct : public Construct {

public:
    std::vector<std::pair<Op, unique_ptr<Construct>>> elems;

    MultiOpConstruct(const char *name, ConstructType ct)
        : Construct(name, false, ct) { }
    void serialize(ostream &s, int level = 0) const override;

    /* Special methods */
    EvalValue eval_first_rvalue(EvalContext *ctx) const;

protected:
    void clone_ops_into(MultiOpConstruct &d) const {
        for (const auto &pr : elems)
            d.elems.emplace_back(pr.first, clone_as(pr.second));
    }
};

template <class ElemT = Construct>
class MultiElemConstruct : public Construct {

public:
    typedef ElemT ElemType;
    std::vector<unique_ptr<ElemType>> elems;

    MultiElemConstruct(const char *name, ConstructType ct)
        : Construct(name, false, ct)
    { }

    void serialize(ostream &s, int level = 0) const override;

protected:
    void clone_elems_into(MultiElemConstruct &d) const {
        for (const auto &e : elems)
            d.elems.push_back(clone_as(e));
    }
};

template <class T>
void MultiElemConstruct<T>::serialize(ostream &s, int level) const
{
    std::string indent(level * 2, ' ');

    s << indent;
    s << name << "(\n";

    for (const auto &e: elems) {
        e->serialize(s, level + 1);
        s << endl;
    }

    s << indent;
    s << ")";
}

inline ostream &operator<<(ostream &s, const Construct &c)
{
    c.serialize(s);
    return s;
}

class Literal : public Construct {

public:

protected:
    /* Lets a concrete literal carry a ConstructType tag (LiteralInt uses it to
     * be recognized without a dynamic_cast on the hot compound-assign path). */
    Literal(ConstructType ct) : Construct("Literal", true, ct) { }
};

class LiteralInt final: public Literal {

    const int_type value;

public:

    LiteralInt(int_type v) : Literal(ConstructType::lit_int), value(v) { }

    int_type ival() const { return value; }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override {
        return value;
    }

    int_type eval_int(EvalContext *ctx) const override { return value; }
    float_type eval_float(EvalContext *ctx) const override {
        return static_cast<float_type>(value);
    }

    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralInt>(value);
        copy_base_fields(*c);
        return c;
    }
};

/* The `true` / `false` literals - the two values of the bool type. */
class LiteralBool final: public Literal {

    const bool value;

public:

    LiteralBool(bool v)
        : Literal(ConstructType::lit_bool), value(v) { }

    bool bval() const { return value; }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override {
        return EvalValue(value);
    }

    /* a bool is 0/1 in the unboxed numeric path (bool <= int <= float) */
    int_type eval_int(EvalContext *ctx) const override { return value; }
    float_type eval_float(EvalContext *ctx) const override { return value; }

    void serialize(ostream &s, int level = 0) const override {
        s << std::string(level * 2, ' ')
          << (value ? "Bool(true)" : "Bool(false)");
    }

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralBool>(value);
        copy_base_fields(*c);
        return c;
    }
};

class LiteralFloat final: public Literal {

    const float_type value;

public:

    LiteralFloat(float_type v)
        : Literal(ConstructType::lit_float), value(v) { }

    float_type fval() const { return value; }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override {
        return value;
    }

    float_type eval_float(EvalContext *ctx) const override { return value; }

    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralFloat>(value);
        copy_base_fields(*c);
        return c;
    }
};

class LiteralNone final: public Literal {

public:

    LiteralNone() : Literal(ConstructType::lit_none) { }
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralNone>();
        copy_base_fields(*c);
        return c;
    }
};

class NopConstruct final: public Construct {

public:

    NopConstruct() : Construct("nop", true, ConstructType::nop) { }

    void serialize(ostream &s, int level = 0) const override {
        /* NopConstructs should never remain in the final syntax tree */
        throw InternalErrorEx();
    }

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<NopConstruct>();
        copy_base_fields(*c);
        return c;
    }
};

class LiteralStr final: public Literal {

    EvalValue value;

public:

    LiteralStr(const std::string_view &v);
    LiteralStr(const EvalValue &v)
        : Literal(ConstructType::lit_str), value(v) { }
    LiteralStr(EvalValue &&v)
        : Literal(ConstructType::lit_str), value(std::move(v)) { }

    const EvalValue &strval() const { return value; }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override {
        return value;
    }

    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralStr>(value);
        copy_base_fields(*c);
        return c;
    }
};

class LiteralArray final: public MultiElemConstruct<> {

public:

    /*
     * The literal's static ELEMENT type, when it is a numeric kind the
     * elements must be WIDENED to (i: a bool becomes an int; f: an int or
     * bool becomes a float) - stamped by the inferencer (annotate_hints).
     * `[fi, 2.5]` is an array<float> whatever position it is written in,
     * so its int element is stored as a float: every typed reader (the
     * VM's element tiers) trusts the element type, and the tree-walker
     * binding the raw int was the divergence (task #75).
     */
    DeclType elem_coerce = DeclType::none;

    /*
     * The right side of a multi-assignment (`x, y = [12, 2.5]`), unpacked
     * element by element AS WRITTEN (README): the const evaluator does not
     * widen it to its joined type either - `const x, y = [12, 2.5]` gave
     * `x` the float 12.0 where `var x, y = ..` gave the int 12. Stamped by
     * the parser (pExpr14).
     */
    bool unpacked = false;

    /*
     * A declaration's annotation gives this literal its element type
     * (`array<dyn> a = [1, 2.5, true]`): the const evaluator builds it
     * as that type says (elem_coerce), never by the join of its own
     * values - joined, the parse-time bake held 1.0 and 1.0 where the
     * same literal built at run time (-nc) held 1 and true (RULE 2).
     * Stamped by the parser (stamp_literal_annot), before the bake.
     */
    bool annotated = false;

    LiteralArray()
        : MultiElemConstruct<>("LiteralArray",
                               ConstructType::lit_arr) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralArray>();
        copy_base_fields(*c);
        clone_elems_into(*c);
        c->elem_coerce = elem_coerce;
        c->unpacked = unpacked;
        c->annotated = annotated;
        return c;
    }
};

/*
 * A const array/dict *value* baked into the tree as a single node, the way
 * LiteralStr bakes a string. The const-folder produces this (instead of
 * expanding the value into one Construct per element) when an operation over
 * const objects yields an array/dict - so `const y = x[1:3]` stores one node
 * holding the result, not N element literals. The stored `value` is standalone
 * (cloned at bake time, so a small slice of a huge const array does not pin the
 * huge buffer).
 *
 * do_eval hands out a *fresh, fully-mutable deep copy* of `value` on every
 * evaluation - exactly what the old per-element LiteralArray/LiteralDict
 * produced at runtime (see make_mutable_clone in eval.cpp). That freshness is
 * required: a `var` bound to it must be writable, and re-evaluating the node (a
 * loop body, a function called twice) must never observe a prior mutation.
 * Const immutability is enforced earlier, by folding const reads to literals,
 * not by runtime element flags.
 *
 * It is const (is_const = true) but deliberately NOT a `Literal`: in this
 * codebase `Literal` means a *scalar* literal (auto-const's is_scalar_literal
 * keys off it), and an array/dict value must not be mistaken for a promotable
 * scalar - just as LiteralArray/LiteralDict are not Literals either.
 */
class LiteralObj final: public Construct {

    EvalValue value;

    /*
     * True when this value materializes a `const`-decl target: do_eval then
     * hands out a deep read-only copy (see make_const_clone in eval.cpp).
     * False for a `var` target / read-only consumer: a fresh mutable copy.
     */
    bool immutable;

public:

    /* It replaced a container literal written in the source (`[1, 2]`),
     * not a folded call or name: a FRESH value, which a declared container
     * type may give its element type (the inferencer's literal_into) as
     * the unfolded LiteralArray / LiteralDict gets it under -nc. */
    bool from_literal = false;

    /* It replaced a node that builds its array to its destination's type
     * at run time - a container literal, or a call to a builtin that reads
     * its ArrHint (builtin_takes_arr_hint) - so it takes that storage when
     * folded too. Any other folded value (`clone(a)`, `sort(a)`, `a + b`)
     * keeps the storage it was built with, as the unfolded node does
     * (#97: `var dyn d = clone(K)` was general folded and flat under -nc). */
    bool takes_hint = false;

    /* Q2: it replaced a node that makes its container with the TYPE of
     * the place it is bound to - a container literal, a call to a builtin
     * that builds one (builtin_builds_container), an array sum - so the
     * inferencer types the baked value by that place too. Any other
     * folded value - a user function's result - keeps the type it was
     * made with, as the unfolded call's does (a run-time `var a = [..]`
     * in the function is typed there). */
    bool typed_by_place = false;

    LiteralObj(const EvalValue &v, bool immutable = false)
        : Construct("LiteralObj", true, ConstructType::lit_obj)
        , value(v)
        , immutable(immutable) { }
    LiteralObj(EvalValue &&v, bool immutable = false)
        : Construct("LiteralObj", true, ConstructType::lit_obj)
        , value(std::move(v))
        , immutable(immutable) { }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    /* The baked const value (read-only). Used by the type inferencer to derive
     * the static type of a folded const array/dict literal. */
    const EvalValue &literal_value() const { return value; }
    /* The inferencer's one rewrite of it: a literal stored into a declared
     * container type it fits widens to that type (widen_baked_value) */
    void set_literal_value(EvalValue v) { value = std::move(v); }

    /* Whether do_eval shares the value (const target) vs a mutable clone (var).
     * Read by the VM codegen to bake a LoadLiteralObjV pool entry. */
    bool is_immutable() const { return immutable; }

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralObj>(value, immutable);
        copy_base_fields(*c);
        c->from_literal = from_literal;
        c->takes_hint = takes_hint;
        c->typed_by_place = typed_by_place;
        return c;
    }
};

class LiteralDictKVPair final: public Construct {

public:
    unique_ptr<Construct> key;
    unique_ptr<Construct> value;

    LiteralDictKVPair()
        : Construct("LiteralDictKVPair", false,
                    ConstructType::lit_dict_kv) { }
    void serialize(ostream &s, int level = 0) const override;
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override {
        throw InternalErrorEx(); /* Construct not meant to be evaluated directly */
    }

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralDictKVPair>();
        copy_base_fields(*c);
        c->key = clone_as(key);
        c->value = clone_as(value);
        return c;
    }
};

class LiteralDict final: public MultiElemConstruct<LiteralDictKVPair> {

public:

    /* the dict's static VALUE type's widening, as LiteralArray's
     * elem_coerce (keys are left as written) */
    DeclType val_coerce = DeclType::none;
    DeclType key_coerce = DeclType::none;   /* the same, for the keys */
    bool annotated = false;     /* as LiteralArray's, keys and values */

    LiteralDict()
        : MultiElemConstruct<LiteralDictKVPair>(
              "LiteralDict", ConstructType::lit_dict) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<LiteralDict>();
        copy_base_fields(*c);
        clone_elems_into(*c);
        c->val_coerce = val_coerce;
        c->key_coerce = key_coerce;
        c->annotated = annotated;
        return c;
    }
};


class Identifier final: public Construct {

public:

    const UniqueId *uid;
    ResolvedSym sym;        /* filled in by the name-resolution pass */

    /* `_` is the DESTRUCTURING PLACEHOLDER: in a `foreach` loop var or an
     * `IdList` (multi-assign) target position it is NOT declared and NOT bound
     * (its array slot is skipped), and it may repeat - so `var a, _, b =
     * [1,2,3]` binds a=1, b=3 and drops the middle. It is a normal name in any
     * other position. */
    bool is_underscore() const { return uid->val == "_"; }

    /* A compiler-made reference to the BUILTIN of this name, which no user
     * name shadows: the `box(...)` a `box<T> n;` declaration's zero value
     * calls (a program may well have its own `box`). The inferencer and the
     * resolver bind it to the builtin table only. */
    bool builtin_only = false;

    /*
     * Only meaningful when this Identifier is a function parameter (an element
     * of FuncDeclStmt::params). `const_param` is set by the parser for a param
     * declared `const` (e.g. `func f(const x, y)`); `auto_const_param` is set
     * by the resolver when a (non-const-declared) param is never reassigned in
     * the body, so it is effectively const. Both make isconst() true for it.
     */
    bool const_param = false;
    bool auto_const_param = false;

    /*
     * TDZ (#131): this use names a symbol that IS declared in an enclosing
     * scope but whose declaration has not been walked yet. Only ever set on
     * a LAZY builtin's argument (`defined`/`isconst`/`isconstdecl`), because
     * every other use in that position is a compile error
     * (UseBeforeBindingEx). It is what makes `defined(a)` before `var a`
     * fold to TRUE - the name exists; it is merely unbound.
     */
    bool in_tdz = false;

    /*
     * Type-inference modifiers (see plans/archived/type-inference.md). Set by the parser
     * for a param or a var/const declared `opt` (nullable: may hold `none`) or
     * `dyn` (dynamically typed: behaves as today, inference does not constrain
     * it). Only meaningful on a declaration / parameter identifier.
     */
    bool opt_mod = false;
    bool dyn_mod = false;

    /*
     * Explicit type annotation (`int x = ...`, `func f(str s)`). `none` when the
     * declaration is a plain `var`/`const`/inferred param. Propagated by the
     * resolver from a declaration to every use, so an assignment can coerce.
     */
    DeclType decl_type = DeclType::none;

    /* For a struct-typed declaration (`A obj`), the struct type (decl_type is
     * then DeclType::strct). The inferencer pins the var to this exact type. */
    const StructTypeDef *decl_struct = nullptr;

    /* For a PARAMETERIZED container declaration (`array<int> a`,
     * `dict<str, Point> m`): the recursive element/key/value type (decl_type is
     * then DeclType::arr / DeclType::dict). Null for the generic `array`/`dict`
     * form, whose element type stays inferred. */
    std::shared_ptr<TypeAnnot> decl_annot;

    /*
     * The parser resolved this name to a CLASS descriptor. A use of one -
     * in practice a construction - makes a function impure: each
     * construction is a new object with its own identity, so folding or
     * de-duplicating the call would merge objects the program can tell
     * apart (func_body_is_pure).
     */
    bool names_class = false;

    /*
     * The VARIABLE a redirected call still reads. A call through a
     * var-bound lambda TEMPLATE (`var f = func(x) => x; f(1)`) is
     * redirected by the inferencer to an instance, `lambda$N`, a
     * function bound at the top of the program - but the call names
     * `f`, and `f` binds where it is written (README). So the callee
     * Identifier of such a call keeps the original `f` Identifier here:
     * the resolver resolves it as an ordinary read (the TDZ, the step 7
     * prover and the warnings see it), and when it names a GLOBAL
     * (`live_guard`) every engine reads it before the call, so a call
     * made before `var f = ...` ran raises UnboundSymbolEx as `-nti`
     * does. A local `f` needs no check: a use the TDZ allows runs after
     * the declaration. Compile-time only - no Construct survives.
     */
    unique_ptr<Identifier> bind_guard;

    /* The guard an engine must read before the call: a GLOBAL one (or a
     * REPL name the map holds), else null. */
    const Identifier *live_guard() const {
        if (!bind_guard)
            return nullptr;
        const SymKind k = bind_guard->sym.kind;
        return k == SymKind::global || k == SymKind::unresolved
            ? bind_guard.get() : nullptr;
    }

    Identifier(const std::string_view &str)
        : Construct("Id", false, ConstructType::id)
        , uid(UniqueId::get(str))
    { }

    std::string_view get_str() const { return uid->val; }
    void serialize(ostream &s, int level = 0) const override;
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    int_type eval_int(EvalContext *ctx) const override;
    float_type eval_float(EvalContext *ctx) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Identifier>(get_str());
        copy_base_fields(*c);
        c->sym = sym;
        c->const_param = const_param;
        c->in_tdz = in_tdz;
        c->auto_const_param = auto_const_param;
        c->opt_mod = opt_mod;
        c->dyn_mod = dyn_mod;
        c->decl_type = decl_type;
        c->decl_struct = decl_struct;
        c->decl_annot = decl_annot;   /* shared: TypeAnnot is immutable */
        c->names_class = names_class;
        c->builtin_only = builtin_only;
        if (bind_guard)
            c->bind_guard.reset(static_cast<Identifier *>(
                bind_guard->clone().release()));
        return c;
    }
};

class ExprList final: public MultiElemConstruct<> {

public:

    /*
     * Named-argument labels, parallel to `elems`. A *transient* carrier from
     * the parser to the inferencer's lower_named_args() desugaring step, which
     * rewrites a named call into a plain positional one and clears these. EMPTY
     * means every argument is positional (the common case, zero overhead);
     * otherwise it is sized == elems.size(), with arg_names[i] == nullptr for a
     * positional argument and the param label (an interned UniqueId, so it is
     * pointer-comparable to a param Identifier's `uid`) for a named one. By the
     * time any later pass (resolve_names, the optimizers, eval) sees this list
     * it is positional again, so named args have zero effect on them.
     */
    std::vector<const UniqueId *> arg_names;

    /*
     * Per-argument numeric WIDENING (empty == none): an in-place builtin
     * storing an argument into a typed container - `append(a, 5)` into an
     * `array<float?>`, insert's dict key and value - stores it converted,
     * as the element store `a[i] = 5` does (Expr14::rv_coerce). Stamped by
     * the inferencer; the tree-walker's adapters apply it, the VM a
     * CoerceNumV on the argument's run slot.
     */
    std::vector<DeclType> arg_widen;
    DeclType widen_of(size_t i) const
    {
        return i < arg_widen.size() ? arg_widen[i] : DeclType::none;
    }
    /* #49: per argument (empty == none), the same builtins' STORED value
     * that may misfit the container's declared element / key / value type
     * - checked after arg_widen, before the builtin runs (the tree-walker's
     * adapters, the VM's CheckFitV on the argument's run slot). */
    std::vector<std::shared_ptr<const FitSpec>> arg_fit;
    const FitSpec *fit_of(size_t i) const
    {
        return i < arg_fit.size() ? arg_fit[i].get() : nullptr;
    }

    ExprList()
        : MultiElemConstruct<>("ExprList",
                               ConstructType::expr_list) { }
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<ExprList>();
        copy_base_fields(*c);
        clone_elems_into(*c);
        c->arg_names = arg_names;
        c->arg_widen = arg_widen;
        c->arg_fit = arg_fit;
        return c;
    }
};

class IdList final: public MultiElemConstruct<Identifier> {

public:

    /* #49: per target of a multi-assignment (empty == none), what it
     * receives may misfit its DECLARED type - an array<dyn> element into
     * an array<int> variable. Checked (value_fits) just before that
     * target's store, so a refusal leaves it and the targets after it
     * unwritten, as a failing coercion does: the tree-walker's
     * store_idlist_target, the VM's CheckFitV on the unpack temp. Of a
     * COMPOUND (`a, b OP= v`), the check is of the target's RESULT, after
     * its operation (#83, as Expr14::res_fit). Stamped by annotate_hints
     * (Inferencer::store_fit). */
    std::vector<std::shared_ptr<const FitSpec>> fits;
    const std::shared_ptr<const FitSpec> &fit_of(size_t i) const
    {
        static const std::shared_ptr<const FitSpec> none;
        return i < fits.size() ? fits[i] : none;
    }

    IdList()
        : MultiElemConstruct<Identifier>("IdList", ConstructType::idlist)
    { }

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<IdList>();
        copy_base_fields(*c);
        clone_elems_into(*c);
        c->fits = fits;
        return c;
    }
};

/* NOT `final`: DirectCallExpr (below) derives from it for the devirtualized
 * direct-call fast path, reusing what/args/serialize/clone helpers. */
/*
 * A stamp naming a FuncDescriptor (CallExpr::callee_desc): the pointer AND
 * the descriptor's serial. A descriptor is freed with its declaration when
 * an optimizer drops one - a lambda folded away after inference stamped a
 * call that could reach it - and the next descriptor allocated may take
 * its address; the pointer then names a live descriptor that is not the
 * one stamped. A consumer trusts a stamp only once the pointer is known
 * live AND the serials agree (Codegen::add_value_callee). Before, the
 * check was the pointer alone, and a non-ASan build put a stray
 * `<lambda>` in tests/functional/76_const_bindings's fa$0 pool that an
 * ASan build (whose quarantine delays reuse) did not.
 */
struct DescStamp {
    const FuncDescriptor *desc = nullptr;
    uint64_t serial = 0;
    DescStamp() = default;
    explicit DescStamp(const FuncDescriptor *d)
        : desc(d), serial(d ? d->serial : 0) { }
    explicit operator bool() const { return desc != nullptr; }
};

class CallExpr: public Construct {

public:
    unique_ptr<Construct> what;
    unique_ptr<ExprList> args;

    /*
     * Devirtualized direct call: when the resolver proves the callee `what` is
     * an identifier bound to a global-table slot, it records the slot here
     * (>= 0). After resolution the swap pass (resolver.cpp) replaces such a
     * CallExpr with a DirectCallExpr, whose do_eval reads the callee straight
     * from the slot. -1 == not a direct call (a plain CallExpr stays one).
     * Carried on the base so the swap can read it off any CallExpr. */
    int direct_func_slot = -1;

    /* VM native-call hint: the inferencer proved the callee is a user FUNCTION
     * (a Func static type - not a struct constructor, whose args
     * construct_struct self-evaluates, nor a builtin). With a global-slot
     * callee (a DirectCallExpr) this lets the VM emit a native CallV: evaluate
     * the args into registers and call do_func_call with the VALUES, instead of
     * node->eval-ing the call. */
    bool vm_direct_func = false;

    /* VM emplace hint (Phase 2b): when this CallExpr is a STRUCT construction,
     * the inferencer stamps the constructed `StructTypeDef *` here (null for a
     * func/builtin/dyn call). It lets the VM fuse `append(struct_arr, Ctor(a))`
     * into an EmplaceStruct that coerces the ctor's arg values into the
     * flat struct array's bytes - no temporary StructObject. */
    const StructTypeDef *vm_struct_ctor_def = nullptr;
    /* Lever 4b: `len(x)` with x statically a non-opt ARRAY (1) or STRING
     * (2) - codegen (which separately proves the callee is the unshadowed
     * len builtin via DirectBuiltinCallExpr) then emits the existing
     * ArrLen/StrLen op instead of the CallBuiltinV marshal. 0 = no proof. */
    unsigned char vm_len_kind = 0;

    /* Analogue for a BOXED (non-POD) struct construction: the inferencer stamps
     * the constructed `StructTypeDef *` here (null for POD - that uses
     * vm_struct_ctor_def instead). The VM lowers it to StructCtorBoxedV (build
     * the boxed StructObject from a value run + per-arg locs), rather than
     * falling back to the tree-walker's construct_struct. */
    const StructTypeDef *vm_struct_boxed_def = nullptr;

    /* A struct construction whose callee is a TYPE ALIAS (`const T = S;`
     * then `T(1)`): the construction is typed and lowered as S's, but the
     * call names T, a const that binds where its declaration runs. When T
     * is a GLOBAL the VM reads it before the arguments (codegen's
     * emit_ctor_guard), so a construction that runs before `const T = S;`
     * did raises UnboundSymbolEx as the tree-walker's read of the callee
     * does - a struct's own name binds at scope entry and needs none. */
    bool ctor_alias = false;

    /*
     * #116 increment 4: THE SINGLE FUNCTION THIS CALL CAN REACH, or null
     * when the callee-set analysis cannot name one (⊤, more than one
     * candidate, an escaped function, a template base). Stamped by the
     * inferencer at the end of infer_one, from a SETTLED analysis over the
     * post-instantiation tree.
     *
     * Its consumer is the #93 ESCAPE ANALYSIS, which otherwise poisons a
     * whole function whenever a call's callee is not a named global slot
     * (`f(x)` where f is a parameter, or a closure held in a variable) - a
     * callee it cannot name could reassign the global some caller passed
     * us. Naming it turns that poison into an ordinary call EDGE.
     *
     * ⛔ DELIBERATELY NOT COPIED BY copy_call_fields, and that is
     * FAIL-CLOSED, not an omission. A clone is a new context - the inliner
     * splices a body and substitutes its parameters, so the callee of the
     * cloned call may be something else entirely. A null stamp means "this
     * pass does not know", which every consumer already treats as the
     * conservative case. DO NOT "complete" copy_call_fields with this
     * field.
     *
     * ⛔ AND IT IS DELIBERATELY NOT READ BY THE STEP-7 PROVER. That tier
     * decides whether a program COMPILES, and this stamp exists only when
     * inference ran - wiring it there would make `-nti` change whether a
     * program is REFUSED. An optimization may consult inference; a
     * compile-error tier may not.
     */
    FuncDeclStmt *callee_fn = nullptr;

    /*
     * #97 E1: the SAME answer as `callee_fn`, held as the callee's
     * program-lifetime DESCRIPTOR instead of its AST node.
     *
     * ⛔ IT EXISTS BECAUSE `callee_fn` CANNOT BE READ LATE, AND THAT IS
     * NOT A STYLE POINT - IT IS A USE-AFTER-FREE. The stamp is written
     * at the end of inference; its first consumer (#93's escape
     * analysis) runs inside `resolve_names`, moments later, while every
     * decl is still alive. The VM CODEGEN runs after the whole optimizer
     * stack, which drops and replaces FuncDeclStmts - so dereferencing
     * `callee_fn->desc` there read freed memory (ASan: heap-use-after-
     * free in add_value_callee, caught on this field's first run).
     *
     * A FuncDescriptor is created at parse time and lives for the whole
     * program - `vm_compile` MOVES it into the VmProgram precisely so it
     * outlives the AST teardown - so holding one is safe at any later
     * stage, which is also why the runtime call model reads descriptors
     * and never decls.
     *
     * ⛔ NOT COPIED BY copy_call_fields either, for `callee_fn`'s exact
     * reason: a clone is a new context and a null stamp is the
     * conservative answer.
     */
    DescStamp callee_desc;
    /*
     * #97 E3 (2026-09-20): the SECOND candidate of a TWO-WAY value call
     * site - `ops[i % 2]` reaching add_op or sub_op. Set together with
     * `callee_desc` when the callee set has exactly two members, neither
     * escaped; null otherwise. `callee_fn` stays null for such a site (the
     * resolver's consumers need ONE function). The JIT's frameless site
     * dispatches on the live descriptor between the two; every other
     * consumer of `callee_desc` treats a site with this set as UNNAMED
     * (jit_baked_callee returns null for a two-entry pool pc). Same
     * lifetime and copy rules as `callee_desc`.
     */
    DescStamp callee_desc2;
    /* #97 (#72): the THIRD and later candidates of a value site the
     * callee-set analysis names at most g_value_cands_max functions for
     * (callee_desc, callee_desc2, then these) - for the splice's guard
     * chain alone; the JIT's frameless dispatch serves exactly two */
    std::vector<DescStamp> callee_desc_more;
    /*
     * Rule 8.2: the closure INSTANCE whose body runs at this site, and
     * its BASE - stamped by the inferencer (stamp_closure_templates) when
     * the callee-set analysis says only that closure template reaches
     * here. The engines call the callee value with the instance's body
     * when the value is the base's closure object (InstanceSelectV), and
     * the value as it is otherwise.
     *
     * ⛔ COPIED BY copy_call_fields, UNLIKE `callee_desc` - and that is the
     * conservative choice here, not a completion of the copy. A null
     * `callee_desc` costs a slower tier; a null instance stamp runs a
     * DIFFERENT BODY (the untyped base), so an AST inliner that pasted a
     * body holding the call and dropped the stamp changed what `typestr`
     * says inside it (RULE 2: `apply(cl, 1)` said "dyn" where -ni said
     * "int"). A copy is sound because the select checks the live value:
     * a pasted call whose callee is another value calls that value.
     */
    DescStamp inst_desc;
    DescStamp inst_base;

    /* Set by the inferencer when the callee's static type is `dyn` (callable at
     * runtime, resolved dynamically). The VM lowers it to CallValueGenericV — a
     * generic value-call that dispatches on the runtime callee (FuncObject /
     * Builtin / struct descriptor / non-callable), byte-identical to the
     * tree-walker's CallExpr::do_eval. */
    bool vm_dyn_callee = false;

    /* Set by the inferencer's fold_type_query when this is a type-query builtin
     * call (type/decltype/typestr/kindstr) whose answer it BAKED into args[0] (a
     * LiteralStr/LiteralObj). The call is then equivalent to args[0], so the VM
     * codegen ELIDES it (emits the baked constant, no builtin call). NOT set
     * under -nti (no fold ran), so a `typestr("hi")` there stays a real call
     * that builds from the runtime value (returns "str", not "hi") - which is
     * why a content check on args[0] alone would be unsound and this flag is
     * needed. */
    bool tq_folded = false;

    /*
     * Bit i is set when argument i's STATIC TYPE could be a callable value (a
     * `Func`, or a `dyn` that might hold one) - i.e. this call might INVOKE it.
     * Stamped by the inferencer (annotate_hints, where types are live); args
     * beyond bit 31 fold into bit 31.
     *
     * DEFAULT ~0u ON PURPOSE: an unstamped call (no inference ran, a node a
     * later pass built, a field a field-by-field copy forgot) must read as
     * "every argument may be callable", which every consumer treats as the
     * conservative case. Purity of the named callback is decided LATER, in
     * specialize_types - `effective_pure` is the RESOLVER's answer and does not
     * exist yet when this is stamped.
     */
    uint32_t callable_arg_mask = ~0u;

    /*
     * Bit i is set when argument i may hold `none` at run time AND may reach
     * a parameter not declared `opt` - so the bind must refuse it (RULE 1:
     * README, "a parameter that is not opt never holds none"). The static
     * check refuses an `opt` argument to a non-opt parameter, but a `dyn`
     * one is non-opt by type and may still hold none (`runtime(none)`, a
     * dyn container's element), so a dyn / unresolved / opt-ish argument
     * sets its bit unless the callee is statically known and the parameter
     * is `opt`. Stamped by annotate_hints; args past bit 31 fold into it.
     * Consumers: codegen, which emits CheckNoneArgsV before such a call
     * (the call op itself is unchanged), and the AST inliner, which keeps
     * such a call a real call.
     *
     * DEFAULT ~0u ON PURPOSE, like callable_arg_mask: an unstamped call
     * (-nti, a node a later pass built) reads as "every argument may be
     * none", the case that keeps the check - narrowed only by the SHAPE
     * test below, which needs no inference.
     */
    uint32_t none_arg_mask = ~0u;

    /*
     * #49: some argument may MISFIT its parameter's declared type at run
     * time - a `dyn` value (or a container with a `dyn` element) reaching
     * a parameter whose ParamDesc::fit the bind must check (value_fits).
     * Stamped by annotate_hints (Inferencer::call_fit_args). The same
     * consumers as none_arg_mask: the tree-walker's bind checks fits only
     * at such a call, codegen emits CheckNoneArgsV before it (which checks
     * fits too), and the AST inliner keeps it a call. DEFAULT TRUE for the
     * same reason that mask defaults to every bit: an unstamped call keeps
     * the check.
     */
    bool fit_args = true;

    /*
     * Parsed inside a `const` declaration's initializer: the one place a
     * CLASS instance may be made at compile time (plans/class-and-box.md -
     * anywhere else, folding or de-duplicating the construction would merge
     * objects the program can tell apart). Read where a construction is
     * evaluated in a const context (CallExpr::do_eval's dispatch).
     */
    bool in_const_decl = false;

    /*
     * The callee NAMES a lazy builtin (defined / isbound / isconst /
     * isconstdecl, which ask about their argument's NAME and never
     * evaluate it) but is the PROGRAM's own symbol of that name - a
     * function, a parameter, a variable. Such a call is an ordinary call:
     * its argument is evaluated, so a name in it must be declared, and no
     * pass may answer it as the builtin would (#133: a declaration beats
     * the builtin it shadows). Until 2026-11-13 the resolver and AutoConst
     * recognized a lazy call by the callee's NAME, so `defined(zork)`
     * called the builtin and answered false in a program declaring its
     * own `func defined`, and the REPL folded `defined(p)` to true over
     * an earlier input's function.
     *
     * Stamped by the inferencer's structural pass (stamp_lazy_calls), the
     * one place that knows: its scopes hold the REPL's earlier inputs too,
     * and it runs under -nti. Default false: an unstamped call is read as
     * the builtin, as before.
     */
    bool user_callee = false;

    /* An argument whose SHAPE cannot evaluate to none: a non-none literal,
     * an operator chain (arithmetic, comparison, logical, bitwise and
     * unary operators yield a value or throw - never none), a typed
     * scalar, an inc-dec, a function literal. */
    static bool arg_never_none(const Construct *e)
    {
        const ConstructType c = ctag(e);
        switch (c) {
        case ConstructType::lit_int: case ConstructType::lit_bool:
        case ConstructType::lit_float: case ConstructType::lit_str:
        case ConstructType::lit_arr: case ConstructType::lit_obj:
        case ConstructType::lit_dict:
        case ConstructType::typed_scalar: case ConstructType::incdec:
        case ConstructType::func_decl:
            return true;
        default:
            return is_multiop_ct(c);
        }
    }

    /* argument i may hold none: its mask bit is set (past bit 31 there is
     * none - assume it may) and its shape does not rule none out */
    bool arg_may_be_none(size_t i) const {
        return (i >= 32 || ((none_arg_mask >> i) & 1u))
               && !arg_never_none(args->elems[i].get());
    }

    /* some argument may bind none to a non-opt parameter (the callee is
     * not known here: codegen asks it for every call it lowers, and
     * every such call has an argument list) */
    bool may_bind_none() const {
        for (size_t i = 0; i < args->elems.size(); i++)
            if (arg_may_be_none(i))
                return true;
        return false;
    }

    /* the bind must check its arguments: a none for a non-opt parameter
     * or a misfit for a typed one (#49) */
    bool check_args() const { return fit_args || may_bind_none(); }

    CallExpr() : Construct("CallExpr", false, ConstructType::call) { }
    explicit CallExpr(const char *name)
        : Construct(name, false, ConstructType::call) { }
    void serialize(ostream &s, int level = 0) const override;
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    /*
     * Copy every CallExpr-level analysis field (NOT `what`/`args`, which the
     * caller moves or clones). THE SINGLE PLACE that enumerates them - both
     * `clone()` and the resolver's devirtualization swap (which builds a
     * DirectCallExpr / CachedCallExpr / DirectBuiltinCallExpr and moves the
     * children over) go through here.
     *
     * A field-by-field copy at each swap site is how `vm_len_kind` was once
     * silently dropped, and how `callable_arg_mask` was dropped the day it was
     * added - each time producing a node that merely LOOKS un-analyzed, so the
     * consumer quietly declines an optimization instead of failing. Add a new
     * field HERE and every path gets it.
     */
    void copy_call_fields(CallExpr &d) const {
        d.direct_func_slot = direct_func_slot;
        d.vm_direct_func = vm_direct_func;
        d.vm_struct_ctor_def = vm_struct_ctor_def;
        d.vm_len_kind = vm_len_kind;
        d.vm_struct_boxed_def = vm_struct_boxed_def;
        d.ctor_alias = ctor_alias;
        d.vm_dyn_callee = vm_dyn_callee;
        d.tq_folded = tq_folded;
        d.callable_arg_mask = callable_arg_mask;
        d.none_arg_mask = none_arg_mask;
        d.fit_args = fit_args;
        d.in_const_decl = in_const_decl;
        d.user_callee = user_callee;
        d.inst_desc = inst_desc;            /* rule 8.2 - see inst_desc */
        d.inst_base = inst_base;
    }

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<CallExpr>();
        copy_base_fields(*c);
        copy_call_fields(*c);
        c->what = clone_as(what);
        c->args = clone_as(args);
        return c;
    }
};

/*
 * A CallExpr whose callee is a known global-table slot (direct_func_slot). Its
 * do_eval reads the callee straight from the slot and, when it holds a
 * FuncObject, jumps to do_func_call - skipping the generic callee eval (the
 * Construct::eval wrapper + Identifier::do_eval), the RValue copy / refcount
 * bump, and the Builtin/Func/Struct dispatch; anything else falls back to
 * CallExpr::do_eval. A SEPARATE node (not a flag on CallExpr) so the plain
 * CallExpr::do_eval is left byte-for-byte unchanged - builtin calls in tight
 * loops are not perturbed. Created by the swap pass in resolver.cpp.
 */
class DirectCallExpr: public CallExpr {

public:
    DirectCallExpr() : CallExpr("DirectCallExpr") { }
    DirectCallExpr(const char *name) : CallExpr(name) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<DirectCallExpr>();
        copy_base_fields(*c);
        copy_call_fields(*c);
        c->what = clone_as(what);
        c->args = clone_as(args);
        return c;
    }
};

/*
 * A devirtualized call to a CACHEABLE pure recursive function (the v3 fib win):
 * like DirectCallExpr but routes through cached_call so the per-frame PureCache
 * dedups the recursion's duplicate self-calls. It is a SEPARATE node precisely
 * so the plain DirectCallExpr path pays NO per-call cache check. The devirt pass
 * creates it only for a global func the inliner marked cache_results.
 */
class CachedCallExpr final: public DirectCallExpr {

public:
    CachedCallExpr() : DirectCallExpr("CachedCallExpr") { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<CachedCallExpr>();
        copy_base_fields(*c);
        copy_call_fields(*c);
        c->what = clone_as(what);
        c->args = clone_as(args);
        return c;
    }
};

/*
 * A CallExpr whose callee is an unshadowed builtin (`SymKind::builtin`). The
 * builtin table is an immutable singleton, so the swap pass (resolver.cpp) bakes
 * the builtin's function pointer into `builtin` at compile time, and do_eval
 * calls it straight (`builtin.func(ctx, args)`) - no callee eval (the
 * Construct::eval wrapper + Identifier::do_eval + builtin-slot read), no RValue,
 * no is<Builtin> dispatch. Even leaner than DirectCallExpr: a builtin is always
 * defined and can't be reassigned, so there is no slot read, no defined check,
 * and no soundness fallback. Builtins still get the **caller's** ctx and the
 * **unevaluated** args (`args.get()`), exactly like the generic path. do_eval
 * preserves the generic path's args-loc error stamping. Never created in the
 * REPL (builtins are map-resident there, not SymKind::builtin).
 */
class DirectBuiltinCallExpr final: public CallExpr {

public:
    Builtin builtin{nullptr};   /* baked from builtin_slot() at resolve time */
    /* A MUTATING (lvalue-arg0) builtin (append/pop/...): its native form is
     * builtin.func_lv, and arg0 must be handed over as an LValue*, not a value.
     * Discriminates the Builtin union (func_v vs func_lv) for the VM. */
    bool lvalue_arg0 = false;
    /* A REST-NATIVE mutating builtin (insert/erase): its `rest` args - the TAIL
     * ARGS BY VALUE (args 1..n, everything after the arg0 lvalue) - are
     * pre-evaluated, so the VM's CallBuiltinLV forms a register run for them
     * and passes it as `rest`. A self-eval one (append/push/pop/intptr) leaves
     * this false and reads its args off the node. Needs lvalue_arg0. */
    bool lvalue_rest_native = false;
    /* A REST-NATIVE-CAPABLE mutating builtin (append/push): its single value arg
     * CAN be pre-evaluated (rest-native) - but only in the PLAIN case, since the
     * construct-in-place ctor case is EmplaceStruct and the subscript-target case
     * is CallBuiltinLVElem (self-eval). So unlike lvalue_rest_native (insert/erase
     * = ALWAYS rest-native), this is a CAPABILITY: the codegen decides PER-OP
     * whether to compile the value into a rest run, marking that specific
     * CallBuiltinLV op (via a valid `b` restbase). The VM handler then chooses
     * rest vs self-eval per-op (`in.b.is_lit`), NOT from this flag. Needs
     * lvalue_arg0; mutually exclusive with lvalue_rest_native. */
    bool lvalue_rest_capable = false;
    /* 0 = not map/filter; 1 = map; 2 = filter. Set by the devirtualize pass
     * from the callee name, so the codegen can emit the validate-first
     * CheckFuncV + MapFilterV sequence (map/filter must validate arg0 before
     * evaluating arg1, so they can't take the eager value ABI). */
    int map_filter_kind = 0;

    DirectBuiltinCallExpr() : CallExpr("DirectBuiltinCallExpr") { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<DirectBuiltinCallExpr>();
        copy_base_fields(*c);
        copy_call_fields(*c);
        c->what = clone_as(what);
        c->args = clone_as(args);
        c->builtin = builtin;
        c->lvalue_arg0 = lvalue_arg0;
        c->lvalue_rest_native = lvalue_rest_native;
        c->lvalue_rest_capable = lvalue_rest_capable;
        c->map_filter_kind = map_filter_kind;
        return c;
    }
};

/*
 * An INLINED call to a block-bodied function. `elem` is the callee's body (a
 * Block) after the inliner cloned it and substituted the params with the call
 * arguments. do_eval runs that body behind its OWN FlowState boundary, so a
 * `return` inside the body yields THIS expression's value instead of returning
 * from the caller - which lets a block body (with early returns) be spliced in
 * any expression position with no statement hoisting. Created by the inliner's
 * try_inline_block; see resolver.cpp. As a SingleChildConstruct it is
 * auto-traversed by every for_each_child walk (specialize_types descends into
 * the body, refold/coderender too). v1: only no-locals bodies (params + ifs +
 * returns), so the body holds no callee-frame slot references after
 * substitution and needs no frame remapping.
 */
class InlinedCallExpr final: public SingleChildConstruct {

public:

    InlinedCallExpr()
        : SingleChildConstruct("InlinedCall",
                               ConstructType::inlined_call) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<InlinedCallExpr>();
        copy_base_fields(*c);
        c->elem = clone_as(elem);
        return c;
    }
};

/*
 * A normalized view of one callee parameter, enough to desugar named arguments
 * against it: the interned name (pointer-comparable to ExprList::arg_names) and
 * whether it is optional. Both desugaring sites build a vector of these from
 * their own param representation (the parser from a FuncObject's `Identifier`s,
 * the inferencer from its `TypeSym`s) and hand it to desugar_named_call.
 */
struct ParamSpec {
    const UniqueId *name;
    bool opt;
};

/*
 * Rewrite a named-argument call (`call->args` carries ExprList::arg_names) into
 * the equivalent positional one: map each label to its parameter by name,
 * enforce the strict ordering (a leading run of positional args, then names in
 * declaration order), fill a skipped interior optional with `none`, and replace
 * `call->args` with the positional list. Reordering / duplicate / unknown name
 * / too-many / missing-required throw a compile-time TypeMismatchEx /
 * WrongArgCountEx. The single source of truth shared by both desugaring sites
 * (parser const-fold path and the inferencer's lower_named_args).
 */
void desugar_named_call(CallExpr *call, const std::vector<ParamSpec> &params);

/*
 * The builtins that build their result array to the storage of the place
 * it is bound to (the ArrHint the inferencer stamps on the call's
 * arguments): range, array, make_array, keys, values, map, filter. Every
 * other builtin's result keeps the storage it builds. The one list - the
 * inferencer stamps the hint by it, and the parser marks a folded call by
 * it (LiteralObj::takes_hint).
 */
bool builtin_takes_arr_hint(std::string_view name);

/*
 * Q2: the builtins whose result is a container they BUILD, which the call
 * gives its type (ArgLocs::ctype): the inferencer stamps it, and the
 * parser marks a folded call by it (LiteralObj::typed_by_place).
 */
bool builtin_builds_container(std::string_view name);

/*
 * Q2: those of them whose result is a COPY of their argument - which
 * keeps its source's type (the call's type only types an untyped one),
 * so a folded call is not typed by its place (LiteralObj::typed_by_place)
 */
bool builtin_copies_container(std::string_view name);

class Expr01 final: public SingleChildConstruct {

public:
    Expr01()
        : SingleChildConstruct("Expr01", ConstructType::expr01) { }

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr01>();
        copy_base_fields(*c);
        c->elem = clone_as(elem);
        return c;
    }
};

class Expr02 final: public MultiOpConstruct {

public:

    Expr02()
        : MultiOpConstruct("Expr02", ConstructType::expr02) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr02>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};


class Expr03 final: public MultiOpConstruct {

public:

    Expr03()
        : MultiOpConstruct("Expr03", ConstructType::expr03) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr03>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

class Expr04 final: public MultiOpConstruct {

public:

    Expr04()
        : MultiOpConstruct("Expr04", ConstructType::expr04) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr04>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

/* shift: << >> >>>  (binds below `+ -`, above the comparisons - like C) */
class Expr05 final: public MultiOpConstruct {

public:

    Expr05()
        : MultiOpConstruct("Expr05", ConstructType::expr05) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr05>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

class Expr06 final: public MultiOpConstruct {

public:

    Expr06()
        : MultiOpConstruct("Expr06", ConstructType::expr06) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr06>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

class Expr07 final: public MultiOpConstruct {

public:

    Expr07()
        : MultiOpConstruct("Expr07", ConstructType::expr07) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr07>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

/* bitwise AND `&` (binds below `== !=`, above `^`, like C) */
class Expr08 final: public MultiOpConstruct {

public:

    Expr08()
        : MultiOpConstruct("Expr08", ConstructType::expr08) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr08>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

/* bitwise XOR `^` (binds below `&`, above `|`, like C) */
class Expr09 final: public MultiOpConstruct {

public:

    Expr09()
        : MultiOpConstruct("Expr09", ConstructType::expr09) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr09>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

/* bitwise OR `|` (binds below `^`, above `&&`, like C) */
class Expr10 final: public MultiOpConstruct {

public:

    Expr10()
        : MultiOpConstruct("Expr10", ConstructType::expr10) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr10>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

class Expr11 final: public MultiOpConstruct {

public:

    Expr11()
        : MultiOpConstruct("Expr11", ConstructType::expr11) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr11>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

class Expr12 final: public MultiOpConstruct {

public:

    Expr12()
        : MultiOpConstruct("Expr12", ConstructType::expr12) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr12>();
        copy_base_fields(*c);
        clone_ops_into(*c);
        return c;
    }
};

/*
 * A specialized scalar expression, produced by the M8 type specializer
 * (specialize_types, inferencer.cpp) from a generic Expr03/04/06/07/11/12/02
 * whose operands the inferencer proved are int/float. It evaluates through
 * eval_int()/eval_float() with no num_bin_op promotion dispatch, no PMF virtual
 * call, and no intermediate EvalValue boxing - the tree-walker's speed payoff.
 * `kind` is the operand/result kind (i or f). `cat` selects the operation
 * family; `elems` mirrors MultiOpConstruct (the leading op is Op::invalid).
 */
class TypedScalarExpr final: public Construct {

public:
    enum class Cat : unsigned char { arith, cmp, logical, neg, lnot };

    Cat cat;
    TypeHint kind;     /* operand kind (i/f); result is `kind` except cmp/lnot */
    std::vector<std::pair<Op, unique_ptr<Construct>>> elems;

    TypedScalarExpr(Cat cat, TypeHint kind)
        : Construct("TypedScalarExpr", false,
                    ConstructType::typed_scalar)
        , cat(cat), kind(kind) { }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    int_type eval_int(EvalContext *ctx) const override;
    float_type eval_float(EvalContext *ctx) const override;
    /* the un-wrapped bodies; eval_int/eval_float add the inlined-at frame
     * flush for a node inside an inlined body (task #75 - the typed path
     * bypasses Construct::eval, so without this an error thrown through a
     * typed chain lost its virtual backtrace frames; chain-less nodes call
     * the body directly, zero cost) */
    int_type eval_int_body(EvalContext *ctx) const;
    float_type eval_float_body(EvalContext *ctx) const;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<TypedScalarExpr>(cat, kind);
        copy_base_fields(*c);
        for (const auto &pr : elems)
            c->elems.emplace_back(pr.first, clone_as(pr.second));
        return c;
    }
};

class Expr14 final: public Construct {

public:
    unique_ptr<Construct> lvalue;
    unique_ptr<Construct> rvalue;
    unsigned fl;
    Op op;
    /*
     * A destructure `a, b = <rvalue>` whose rvalue the inferencer PROVED a
     * non-opt array (annotate_hints), and its element kind (i/f, or none
     * for any other element - read boxed). The codegen lowers such an
     * unpack into a length test plus per-target element reads.
     */
    bool unpack_rv_array = false;
    TypeHint unpack_rv_th = TypeHint::none;
    /* A plain store into a DICT element or dict member whose static value
     * type is numeric and wider than the rvalue's (#75 follow-up): the
     * rvalue widens to it (i/f) before the store, in every engine. */
    DeclType rv_coerce = DeclType::none;
    /* An assignment's VALUE (`var z = (a[i] = 3)`) is the stored value: the
     * right-hand side converted to the target's static type - i/f when an
     * element or field target is numeric and wider than the rvalue (a dict
     * target widens its rvalue through rv_coerce instead). Read only where
     * the value is used: the tree-walker's result, the VM's value form. */
    DeclType val_widen = DeclType::none;
    /* #49: the store's VALUE may misfit its place's declared type - a
     * `dyn` (or a container with a `dyn` element) stored into an element,
     * a dict value or a container / box field whose type is fixed. Checked
     * (value_fits) after rv_coerce and before the store, with the value's
     * caret: the tree-walker's handle_single_expr14, the VM's CheckFitV.
     * Stamped by annotate_hints (Inferencer::store_fit); null: no check. */
    std::shared_ptr<const FitSpec> rv_fit;
    /* A COMPOUND into a declared variable whose RESULT may misfit its
     * type (`array<int> a; a += d`, `d` a dyn - maintainer, 2026-11-23:
     * a `dyn` is checked at run time, never refused): checked after the
     * operation and before the store, with the whole compound's caret -
     * the tree-walker's Expr14::do_eval, the VM's CheckFitV
     * (compile_compound_coerced). An int variable converts its result
     * instead (#77). Null: no check. */
    std::shared_ptr<const FitSpec> res_fit;

    Expr14()
        : Construct("Expr14", false, ConstructType::expr14)
        , fl(pNone), op(Op::invalid) { }
    void serialize(ostream &s, int level = 0) const override;
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Expr14>();
        copy_base_fields(*c);
        c->lvalue = clone_as(lvalue);
        c->rvalue = clone_as(rvalue);
        c->fl = fl;
        c->op = op;
        c->unpack_rv_array = unpack_rv_array;
        c->unpack_rv_th = unpack_rv_th;
        c->rv_coerce = rv_coerce;
        c->val_widen = val_widen;
        c->rv_fit = rv_fit;
        c->res_fit = res_fit;
        return c;
    }
};

class IfStmt final: public Construct {

public:
    unique_ptr<Construct> condExpr;
    unique_ptr<Construct> thenBlock;
    unique_ptr<Construct> elseBlock;

    IfStmt() : Construct("IfStmt", false, ConstructType::if_stmt) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<IfStmt>();
        copy_base_fields(*c);
        c->condExpr = clone_as(condExpr);
        c->thenBlock = clone_as(thenBlock);
        c->elseBlock = clone_as(elseBlock);
        return c;
    }
};

class Block final: public MultiElemConstruct<> {

public:
    /*
     * Slot range [slot_start, slot_start + slot_count) of the resolved locals
     * declared inside this block (assigned by the resolver; 0/0 when the block
     * has no slotted locals or its function isn't resolved). A re-entered block
     * (e.g. a loop body) re-binds its locals via their decls, which re-run each
     * iteration, so no slot reset is needed - the range is kept for the
     * scope_free determination below and for documentation.
     */
    int slot_start = 0;
    int slot_count = 0;

    /*
     * Root block only: the interned names of the top-level functions hoisted to
     * GLOBAL-table slots, indexed by slot (the resolver fills it).
     * Block::do_eval sizes the program's GlobalFuncTable from it; the names let
     * globals() / reflection enumerate the (otherwise index-keyed) table. Empty
     * elsewhere.
     */
    std::vector<const UniqueId *> global_func_names;

    /*
     * Parallel to global_func_names (by GLOBAL-table slot): 1 iff that slot is
     * ever an assignment target AFTER its declaration (a function/global
     * REASSIGNED - `f = g`), i.e. NOT write-once. The resolver fills it. The
     * native-call JIT (#55) reads it: a direct call may lower to a native
     * `call` only when its callee slot is write-once (the callee identity is
     * then compile-time-fixed); a reassigned (dynamically-typed) callee stays
     * interpreted in v1 (native in v3 via a runtime type check). Empty == none
     * reassigned (or not the root block).
     */
    std::vector<char> global_slot_reassigned;

    /*
     * Set by the resolver when every declaration in this block is a frame slot
     * (no map-bound decl: no capture, no nested-func name, no slot-budget
     * overflow). Such a block never touches the EvalContext map, so do_eval can
     * run its statements in the parent context and skip building (and tearing
     * down) a per-entry EvalContext - a real win for loop/if bodies, which
     * re-enter every iteration. Default false (keep the scope) is always safe.
     */
    bool scope_free = false;

    Block() : MultiElemConstruct("Block", ConstructType::block) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Block>();
        copy_base_fields(*c);
        clone_elems_into(*c);
        c->slot_start = slot_start;
        c->slot_count = slot_count;
        c->global_func_names = global_func_names;
        c->global_slot_reassigned = global_slot_reassigned;
        c->scope_free = scope_free;
        return c;
    }
};

class BreakStmt final: public ChildlessConstruct {

public:
    BreakStmt()
        : ChildlessConstruct("BreakStmt", ConstructType::brk) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<BreakStmt>();
        copy_base_fields(*c);
        return c;
    }
};

class ContinueStmt final: public ChildlessConstruct {

public:
    ContinueStmt()
        : ChildlessConstruct("ContinueStmt", ConstructType::cont) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<ContinueStmt>();
        copy_base_fields(*c);
        return c;
    }
};

class ReturnStmt final: public Construct {

public:
    unique_ptr<Construct> elem;
    /* The enclosing function's static return type is numeric and wider
     * than this value's (`if (b) return 1; return 2.5;`): the value widens
     * to it (i/f) before it is returned, in every engine (#75 follow-up). */
    DeclType ret_coerce = DeclType::none;

    ReturnStmt(): Construct("ReturnStmt", false, ConstructType::ret) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<ReturnStmt>();
        copy_base_fields(*c);
        c->elem = clone_as(elem);
        c->ret_coerce = ret_coerce;
        return c;
    }
};

class WhileStmt final: public Construct {

public:
    unique_ptr<Construct> condExpr;
    unique_ptr<Construct> body;
    /* The condition is a constant the parser found true (in both fold
     * modes, so `-nc` agrees): the loop ends only by a `break`, a
     * `return` or an exception - the inferencer's always_exits. */
    bool cond_true = false;

    WhileStmt()
        : Construct("WhileStmt", false, ConstructType::while_stmt) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<WhileStmt>();
        copy_base_fields(*c);
        c->condExpr = clone_as(condExpr);
        c->body = clone_as(body);
        c->cond_true = cond_true;
        return c;
    }
};

/*
 * #49: a parameter's ParamDesc::fit - its declared type as a run-time
 * annotation, for a declaration a `dyn` argument can misfit: `bool`,
 * `str`, a struct, a container (generic or parameterized) or a box. Null
 * for an untyped or `dyn` parameter and for `int` / `float`, whose bind
 * converts (and refuses what it cannot).
 */
inline std::shared_ptr<const TypeAnnot> param_fit_annot(const Identifier *p)
{
    if (p->dyn_mod)
        return nullptr;
    std::shared_ptr<TypeAnnot> t;
    switch (p->decl_type) {
    case DeclType::b: case DeclType::s:
        t = std::make_shared<TypeAnnot>();
        t->kind = p->decl_type;
        break;
    case DeclType::strct:
        if (!p->decl_struct)
            return nullptr;
        t = std::make_shared<TypeAnnot>();
        t->kind = DeclType::strct;
        t->strct = p->decl_struct;
        break;
    case DeclType::arr: case DeclType::dict: case DeclType::box:
        if (p->decl_annot)
            t = std::make_shared<TypeAnnot>(*p->decl_annot);
        else {
            t = std::make_shared<TypeAnnot>();
            t->kind = p->decl_type;
        }
        break;
    default:
        return nullptr;
    }
    t->opt = p->opt_mod;
    return t;
}

class FuncDeclStmt final: public Construct {

public:
    unique_ptr<Identifier> id;  /* NULL when the func is defined inside an expr */
    unique_ptr<IdList> captures;
    unique_ptr<IdList> params;
    unique_ptr<Construct> body;

    /*
     * The function's RUNTIME identity (funcdesc.h): every field the runtime
     * reads - resolved/frame_size (Frame build), the param/capture metadata
     * (binding, closure creation, signature()), purity flags, display_name,
     * the compiled chunk - lives in the DESCRIPTOR, not on this node, so a
     * FuncObject holds no AST pointer and the `-vm` teardown can free the
     * tree. The decl OWNS it (`desc_owner`) until vm_compile moves ownership
     * into the VmProgram; `desc` is the stable raw alias the compiler passes
     * write through (resolver: resolved/frame_size/captures/effective_pure;
     * inliner: cache_results/display_name; precompile: vm_chunk).
     * sync_params() (parse end + clone) snapshots the param Identifiers.
     */
    unique_ptr<FuncDescriptor> desc_owner;
    FuncDescriptor *const desc;

    /*
     * `slot_writes[i]` counts how many times slot i is written in the body: for
     * a param that's body reassignments only (so 0 == never reassigned); for a
     * local it includes the declaration (so 1 == declared once, never
     * reassigned == write-once). Slots 0..params-1 are the params. Used by the
     * auto-const folder and to detect auto-const parameters. COMPILE-only.
     */
    std::vector<int> slot_writes;

    /*
     * Set by the inferencer for ANY base template's decl (every
     * `FuncInfo::is_template`, value-used or not - a superset of
     * is_template_base). `specialize_types` SKIPS a template base's body: a base
     * is a monomorphization shell, not run with fixed types - it is CLONED per
     * concrete signature (each clone specialized separately) and, when
     * value-used, run GENERICALLY (boxed) for indirect dispatch. Specializing it
     * (e.g. `int OP dyn` -> a typed-int node) would corrupt a clone of a
     * DIFFERENT signature (a float instance's eval_int on a float param) and an
     * indirect call with a non-int arg. A clone (an instance) leaves this false.
     */
    bool is_template = false;
    /*
     * Rule 8.2 (plans/strict-container-types.md section 10): this decl is
     * an INSTANCE of the closure template `closure_instance_of` (its
     * base): a typed copy of that lambda the inferencer put at the root.
     * Nothing evaluates it - neither engine makes a closure of it; a call
     * site the instance serves calls the BASE's closure object with this
     * body (CallExpr::inst_desc, InstanceSelectV), so its captures are
     * that object's. Its capture descriptors are the base's (the resolver
     * copies them).
     */
    const FuncDeclStmt *closure_instance_of = nullptr;
    /* Rule 8.2, the collapse: a closure template whose one instance serves
     * every site that can reach it is made with that instance's
     * descriptor, and its own body never runs (stamp_closure_templates) */
    const FuncDeclStmt *closure_use = nullptr;

    /*
     * Set by the inferencer when every parameter's static type can be a
     * per-frame pure-call cache KEY (PureCacheKey compares argument values
     * with ==): a scalar, a string, a struct of such, or an array / dict of
     * such - a value compared by IDENTITY (a class instance, a box, a
     * function) or a `dyn` can change while it stays equal to itself, so a
     * cached result would outlive it. The inliner marks `cache_results`
     * only on such a function. COMPILE-only; false without inference.
     */
    bool args_cache_safe = false;

    /*
     * A const-argument SPECIALIZATION (`name$sN`, the inliner's
     * build_specialization): what each parameter was bound to, as a value
     * repr (`1`, `[1, 2]`), or "" for one left a parameter - so the REPL's
     * `:globals` and the `specialize` trace can say what the clone is FOR.
     * Empty for every other function. COMPILE-only, display only.
     */
    std::vector<std::string> spec_args;
    /* spec_args rendered, " with mode = 1, k = [1, 2]" ("" if none) */
    std::string spec_args_str() const;

    FuncDeclStmt()
        : Construct("FuncDeclStmt", false, ConstructType::func_decl)
        , desc_owner(make_unique<FuncDescriptor>())
        , desc(desc_owner.get())
    {
        desc->decl = this;
    }

    /*
     * Snapshot the parse-time param/name metadata into the descriptor: called
     * at the end of pAcceptFuncDecl (so a parse-time const-eval call binds
     * from the descriptor) and by clone(). min_args is computed here too (1 +
     * the index of the last non-opt param; trailing opt params are
     * skippable) - no lazy per-call recompute.
     */
    void sync_params() {
        desc->name = id ? id->uid : nullptr;
        desc->pure_ctx = is_const;
        desc->params.clear();
        desc->min_args = 0;
        if (params) {
            desc->params.reserve(params->elems.size());
            for (size_t i = 0; i < params->elems.size(); i++) {
                const Identifier *p = params->elems[i].get();
                desc->params.push_back({p->uid, p->opt_mod, p->const_param,
                                        p->dyn_mod, p->decl_type});
                /* signature()'s text for an annotation the DeclType
                 * keyword cannot say (a struct, array<T>, box<T>, ...) */
                if (p->decl_type == DeclType::strct || p->decl_annot)
                    desc->params.back().sig_type = UniqueId::get(
                        reflect_decl_annot(p->decl_type, p->decl_struct,
                                           p->decl_annot.get(),
                                           p->opt_mod));
                desc->params.back().fit = param_fit_annot(p);
                if (!p->opt_mod)
                    desc->min_args = static_cast<int>(i) + 1;
            }
        }
    }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<FuncDeclStmt>();
        copy_base_fields(*c);
        c->id = clone_as(id);
        c->captures = clone_as(captures);
        c->params = clone_as(params);
        c->body = clone_as(body);
        c->slot_writes = slot_writes;
        c->args_cache_safe = args_cache_safe;
        /* A fresh descriptor for the clone (its own runtime identity): copy
         * the compile results, re-snapshot the params from the cloned
         * Identifiers, leave the chunk unset (the clone has its own body).
         * The capture kinds/slots re-resolve when the clone is processed. */
        c->desc->resolved = desc->resolved;
        c->desc->frame_size = desc->frame_size;
        c->desc->explicit_pure = desc->explicit_pure;
        c->desc->effective_pure = desc->effective_pure;
        c->desc->display_name = desc->display_name;
        c->desc->captures = desc->captures;
        c->sync_params();
        return c;
    }
};

/*
 * `func f(..) => expr` parses as SUGAR for `{ return expr; }` (one body shape
 * everywhere: every function body is a Block, so the VM compiles it to a
 * chunk and no pass needs an expression-body special case). The passes that
 * OPTIMIZE the sugar - the expression inliner, do_func_call's direct-eval
 * fast path, coderender's `=>` rendering - look through it with this: the
 * inner expression when the body is exactly `{ return <expr>; }`
 * (hand-written or desugared: the two spellings are deliberately
 * indistinguishable), else null. Tag-based (no dynamic_cast) - it runs on
 * do_func_call's hot path.
 */
static inline Construct *func_expr_body(const FuncDeclStmt *fd)
{
    if (!fd->body || !fd->body->is_block())
        return nullptr;
    const Block *b = static_cast<const Block *>(fd->body.get());
    if (b->elems.size() != 1 || b->elems[0]->ct != ConstructType::ret)
        return nullptr;
    return static_cast<const ReturnStmt *>(b->elems[0].get())->elem.get();
}

/*
 * A `struct Name { ... }` declaration (plans/archived/structs.md). Owns the
 * StructTypeDef; do_eval binds the type name to a const descriptor value
 * (t_structtype) in scope, like a func name. Const-evaluable, so a `const`
 * built from the type (construction, `Type.CONST`) folds at parse time.
 */
class StructDeclStmt final: public Construct {

public:
    unique_ptr<Identifier> id;

    /*
     * The struct's type descriptor. The decl OWNS it (`def_owner`) until
     * vm_compile MOVES ownership into the VmProgram - struct instances,
     * t_structtype const-pool values, and the chunk pools all reference it,
     * so it must outlive the AST under -vm. `def` is the stable raw alias
     * every reader uses; it stays valid across the transfer.
     */
    unique_ptr<StructTypeDef> def_owner;
    StructTypeDef *def = nullptr;

    void set_def(unique_ptr<StructTypeDef> d) {
        def_owner = std::move(d);
        def = def_owner.get();
    }

    StructDeclStmt()
        : Construct("StructDeclStmt", true, ConstructType::struct_decl) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;
    unique_ptr<Construct> clone() const override;
};

class Subscript final: public Construct {

public:

    unique_ptr<Construct> what;
    unique_ptr<Construct> index;

    /* Set by the inferencer (annotate_hints) when `what` is statically an ARRAY
     * (not a dict/string). The VM codegen only compiles `a[i]` to a native
     * LoadElem/StoreElem when this holds - a dict subscript stays a fallback, so
     * the VM never wastefully computes the index/value as native operands only
     * to re-evaluate them in the dict fallback path. */
    bool base_array = false;

    /* Set by the inferencer when `what` is statically a DICT (analogous to
     * base_array). The VM compiles a native DictStore for `d[k]=v`/`d[k]OP=v`
     * only when this holds - the runtime type + COW + vivify are handled by
     * the shared Type::subscript path. */
    bool base_dict = false;
    /* Lever 4b: `what` is statically a non-opt STRING - gates the fused
     * ord(s[i]) lowering (OrdCharV: the byte read, no 1-char SharedStr). */
    bool base_str = false;
    /* C1c: the base is statically array<bool> (non-opt elem). Feeds the
     * ELEM-BOOL hint (Instr::opflags bit 6) on StoreElemInt/LoadElemInt,
     * so the JIT's hoist pick guards the bools kind - ADVISORY (a wrong
     * hint fails a runtime guard and the loop runs its cold twin). */
    bool elem_bool = false;
    /* A DICT subscript whose static key type is numeric and wider than the
     * index's: the key widens to it (i/f) - so an int stored under a
     * dict<float, _> is a float key, as its type says (#75 follow-up). */
    DeclType key_coerce = DeclType::none;
    /* #49: the store TARGET's dict key may misfit the dict's declared key
     * type (a `dyn` key into a dict<str, _>) - checked after key_coerce,
     * before the store (subscript_store, the VM's CheckFitV after the
     * key). Stamped only on a store target; null: no check. */
    std::shared_ptr<const FitSpec> key_fit;

    Subscript() : Construct("Subscript", false, ConstructType::subscript) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    int_type eval_int(EvalContext *ctx) const override;
    float_type eval_float(EvalContext *ctx) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Subscript>();
        copy_base_fields(*c);
        c->what = clone_as(what);
        c->index = clone_as(index);
        c->base_array = base_array;
        c->base_str = base_str;
        c->base_dict = base_dict;
        c->elem_bool = elem_bool;
        c->key_coerce = key_coerce;
        c->key_fit = key_fit;
        return c;
    }
};

class Slice final: public Construct {

public:

    unique_ptr<Construct> what;
    unique_ptr<Construct> start_idx;
    unique_ptr<Construct> end_idx;
    /* Set by the inferencer when `what` is statically a non-opt ARRAY or
     * STRING: with int(-proven)/absent bounds such a slice CANNOT throw
     * (pure clamping semantics) - the loop-invariant hoist's
     * zero-iteration safety gate (lever 3). */
    bool base_sliceable = false;

    Slice() : Construct("Slice", false, ConstructType::slice) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<Slice>();
        copy_base_fields(*c);
        c->what = clone_as(what);
        c->start_idx = clone_as(start_idx);
        c->end_idx = clone_as(end_idx);
        c->base_sliceable = base_sliceable;
        return c;
    }
};

struct AllowedExList {

    unique_ptr<IdList> exList;
    unique_ptr<Identifier> asId;
    /* question 25: per exList element, the struct the name resolves to
     * where the clause is written (the clause catches THAT struct only),
     * or null for a built-in exception's name - and for a name the
     * inferencer could not resolve in an OPEN world (the REPL, a
     * parse-time copy), which then matches by name. Set by the
     * inferencer's structural pass; empty when it has not run. */
    std::vector<const StructTypeDef *> defs;
};

class TryCatchStmt final: public Construct {

public:

    unique_ptr<Construct> tryBody;
    unique_ptr<Construct> finallyBody;
    std::vector<std::pair<AllowedExList, unique_ptr<Construct>>> catchStmts;

    TryCatchStmt()
        : Construct("TryCatchStmt", false, ConstructType::try_catch) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<TryCatchStmt>();
        copy_base_fields(*c);
        c->tryBody = clone_as(tryBody);
        c->finallyBody = clone_as(finallyBody);
        for (const auto &cs : catchStmts) {
            AllowedExList ael;
            ael.exList = clone_as(cs.first.exList);
            ael.asId = clone_as(cs.first.asId);
            ael.defs = cs.first.defs;
            c->catchStmts.emplace_back(std::move(ael), clone_as(cs.second));
        }
        return c;
    }
};

class RethrowStmt final: public ChildlessConstruct {

public:

    RethrowStmt(Loc start = Loc(), Loc end = Loc())
        : ChildlessConstruct("RethrowStmt", ConstructType::rethrow,
                             start, end) { }

    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<RethrowStmt>();
        copy_base_fields(*c);
        return c;
    }
};

class ThrowStmt final: public SingleChildConstruct {

public:
    ThrowStmt()
        : SingleChildConstruct("ThrowStmt",
                               ConstructType::throw_stmt) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<ThrowStmt>();
        copy_base_fields(*c);
        c->elem = clone_as(elem);
        return c;
    }
};

class ForeachStmt final: public Construct {

    bool do_iter(EvalContext *ctx,
                 size_type index,
                 const EvalValue *elems,
                 size_type count) const;

public:
    unique_ptr<IdList> ids;
    unique_ptr<Construct> container;
    unique_ptr<Construct> body;
    bool idsVarDecl;
    /* The loop var(s) were written WITHOUT `var` (`foreach (x in a)`). They
     * still DECLARE fresh loop-scoped vars (idsVarDecl is set for them too),
     * but the inferencer rejects the loop if a same-named variable is visible
     * outside the loop - omitting `var` may not silently shadow; write `var x`
     * to shadow on purpose. */
    bool implicit_var = false;
    bool indexed;
    /* VM native-foreach hint (set by the inferencer's annotate_hints ONLY for
     * the sound case: a single, non-indexed loop var over a flat array<int> /
     * array<float>). `none` -> the VM iterates via the tree-walker fallback. */
    TypeHint elem_th = TypeHint::none;
    /* Set by the inferencer for a proven flat `array<bool>` element: the loop
     * var is read as a real BOOL via LoadElemBool (distinct from elem_th i/f -
     * a bool must bind as bool, not 0/1). Rides `container_is_array`. */
    bool elem_is_bool = false;
    /* Set by the inferencer for a single, non-indexed loop var over a proven
     * array with a GENERAL element (str/array/dict/dyn) OR a flat int/float
     * (elem_th i/f). A general element goes native via LoadElemValue (bind the
     * element's EvalValue into the loop var - box-free, no unbox); elem_th i/f
     * is the flat-scalar fast path. Flat bool / POD-struct arrays are NOT set
     * (they need a raw scalar read, not a boxed LoadElemValue). */
    bool container_is_array = false;
    /* Set by the inferencer for a 1-var (or indexed 2-var) loop over a proven
     * STRING: the VM iterates chars with a counted loop (StrLen bound +
     * LoadStrChar per iteration, binding each char as a fresh 1-char string),
     * exactly like the general-array path. */
    bool container_is_str = false;
    /* Set by the inferencer for a non-indexed 1- or 2-var loop over a proven
     * DICT: the VM iterates it natively with a LIVE map iterator
     * (DictIterInit/DictIterNext), binding the key (1-var) or key+value (2-var)
     * box-free. A dict has no O(1) index, so this is a separate loop shape from
     * the counted array foreach. */
    bool container_is_dict = false;
    /* Set by the inferencer for a non-indexed SINGLE-var loop over a DYN
     * container (static type dyn - can't prove array or dict): the VM iterates
     * it with a runtime-dispatching LIVE iterator (ForeachDynInit/Next) that
     * checks array-vs-dict once at init, then binds the element (array) or key
     * (dict) box-free. An unsupported runtime container throws. Keeps the dyn
     * foreach off the tree-walker (native ops instead). */
    bool container_is_dyn = false;
    /* Set by the inferencer (i/f) for a non-indexed 2+-var STRICT-unpack loop
     * over a proven array<array<int>> / array<array<float>> (flat sub-arrays):
     * the VM iterates the outer array counted and, per element, destructures
     * flat sub-array's scalars box-free into the consecutive loop-var slots
     * (UnpackElemInt/Float), with the strict size check. `none` = not this form
     * (a `_`, general/opt sub-array, etc. -> fall back). */
    TypeHint unpack_elem_th = TypeHint::none;
    /* Set by the inferencer for a STRICT-unpack loop (indexed or not) over a
     * proven array<array<...>> whose sub-array is NOT a flat int/float (a
     * general / dyn / str / mixed sub-array, e.g. shopping's [str, float]): the
     * VM unpacks each element's values box-free (UnpackElemValue) into the
     * consecutive loop-var slots. Distinct from unpack_elem_th (flat scalars);
     * this is the general-value analogue, and unlike unpack_elem_th it also
     * covers the `indexed` form (index var = counter, the rest unpacked). */
    bool unpack_elem_value = false;
    /* Set by the inferencer to the (POD) struct def for a single, non-indexed
     * loop over a proven flat array<PodStruct>. The VM iterates it counted and,
     * when the body reads ONLY the loop var's SCALAR FIELDS (`p.x`), reads them
     * DIRECTLY from the array bytes (LoadStructFieldInt/Float) with NO per-
     * iteration StructObject / memcpy - beating the tree-walker's reused-object
     * bind. A whole-`p` use or `p.field` write makes the codegen bail. */
    const StructTypeDef *container_struct_def = nullptr;

    /* Hole 2: per loop variable (empty == none), over a container the
     * compiler sees only through `dyn`, the element it binds may be none
     * while the variable is a `dyn` (never none): checked before the body
     * runs (the tree-walker's do_iter, the VM's CheckFitV after
     * ForeachDynNext), with the variable's caret. Stamped by
     * annotate_hints. */
    std::vector<std::shared_ptr<const FitSpec>> var_fits;
    const FitSpec *var_fit(size_t i) const
    {
        return i < var_fits.size() ? var_fits[i].get() : nullptr;
    }

    ForeachStmt()
        : Construct("ForeachStmt", false, ConstructType::foreach_stmt)
        , idsVarDecl(false), indexed(false) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<ForeachStmt>();
        copy_base_fields(*c);
        c->ids = clone_as(ids);
        c->container = clone_as(container);
        c->body = clone_as(body);
        c->idsVarDecl = idsVarDecl;
        c->implicit_var = implicit_var;
        c->indexed = indexed;
        c->elem_th = elem_th;
        c->container_is_array = container_is_array;
        c->elem_is_bool = elem_is_bool;
        c->container_is_str = container_is_str;
        c->container_is_dict = container_is_dict;
        c->container_is_dyn = container_is_dyn;
        c->unpack_elem_th = unpack_elem_th;
        c->unpack_elem_value = unpack_elem_value;
        c->container_struct_def = container_struct_def;
        c->var_fits = var_fits;
        return c;
    }
};

class MemberExpr final: public Construct {

public:

    unique_ptr<Construct> what;
    EvalValue memId;            /* the name as a SharedStr (dict key) */
    const UniqueId *memUid = nullptr;   /* interned name (struct slot lookup) */
    bool optional = false;      /* `a?.b`: none if `a` is none, else `a.b` */
    /* Set by the inferencer when `what` is statically a DICT (so `d.k` is a
     * dict key read, not a struct field). Gates the VM's P3 typed dict read. */
    bool base_dict = false;
    /* Set by the inferencer when `what` is statically a STRUCT instance (so
     * `s.f = v` is a field store). Gates the VM's native StoreMemberV. */
    bool base_struct = false;
    /* The proven base's StructTypeDef (with base_struct) - lets codegen
     * resolve the field's slot/offset at COMPILE time (the 64_struct_create
     * fix: no runtime name scan). Null when base_struct is false. */
    const StructTypeDef *base_struct_def = nullptr;
    /* The field's slot in base_struct_def, resolved at COMPILE time by the
     * inferencer (-1 = not a field / unproven). Runtime uses it behind a
     * def-identity check, so no name scan runs on a proven member access. */
    int field_slot = -1;
    /* class step 4: the proven base is a non-opt `box<P>` - the same
     * StructObject as a P (base_struct / base_struct_def describe P), but
     * a REFERENCE: two names share it, so a pass that treats a member of
     * a struct VALUE as the variable's own (fr_member_of_value) or reads
     * it out of a flat struct array must not apply. */
    bool base_boxed = false;

    MemberExpr()
        : Construct("MemberExpr", false, ConstructType::member) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    /* do_eval's access step over an ALREADY-EVALUATED base value: an
     * assignable field / dict value, or a value read. A store evaluates
     * the base once and calls this (eval.cpp, member_store). `rooted`: the
     * base outlives this evaluation - a variable, or a store's HELD value
     * (hold_store_base) - so a boxed field may be handed out as an lvalue;
     * a field of a temporary is a value, its object freed after the read. */
    EvalValue access(const EvalValue &dval, bool for_write,
                     bool rooted) const;
    int_type eval_int(EvalContext *ctx) const override;
    float_type eval_float(EvalContext *ctx) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<MemberExpr>();
        copy_base_fields(*c);
        c->what = clone_as(what);
        c->memId = memId;
        c->memUid = memUid;
        c->optional = optional;
        c->base_dict = base_dict;
        c->base_struct = base_struct;
        c->base_struct_def = base_struct_def;
        c->field_slot = field_slot;
        c->base_boxed = base_boxed;
        return c;
    }
};

/*
 * C-style pre/postfix increment/decrement: `++x`, `x++`, `--x`, `x--`. The
 * operand must be an int or float lvalue (the inferencer rejects every other
 * type - including bool - and a const/non-lvalue target). Postfix yields the
 * value BEFORE the change, prefix the value AFTER (exactly as in C).
 */
class IncDecExpr final: public Construct {

public:

    unique_ptr<Construct> lvalue;   /* the operand: an int/float lvalue */
    bool is_prefix;                 /* ++x / --x  (else postfix x++ / x--) */
    bool is_inc;                    /* ++ (else --) */

    IncDecExpr()
        : Construct("IncDecExpr", false, ConstructType::incdec)
        , is_prefix(false), is_inc(true) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<IncDecExpr>();
        copy_base_fields(*c);
        c->lvalue = clone_as(lvalue);
        c->is_prefix = is_prefix;
        c->is_inc = is_inc;
        return c;
    }
};

/*
 * `*b` - the value the box `b` holds (plans/class-and-box.md, step 3): an
 * rvalue that reads it, and a LOCATION - `*b = v`, `*b += v`, `(*b)++`
 * write the box, never the variable `b`. For a `box<P>` the read is a copy
 * (P is a value); a store overwrites the box's fields in place.
 */
class DerefExpr final: public Construct {

public:

    unique_ptr<Construct> elem;     /* the box expression */
    /* The box the inferencer proved `elem` holds (box_load_want's code):
     * 0 = unknown (a dyn), 1 int, 2 float, 3 bool, 4 str, 5 the struct
     * `want_def`. A read checks it, so a typed consumer never finds a
     * misfit a `dyn` laundered into a box<T> place. */
    int want = 0;
    const StructTypeDef *want_def = nullptr;

    DerefExpr() : Construct("DerefExpr", false, ConstructType::deref) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<DerefExpr>();
        copy_base_fields(*c);
        c->elem = clone_as(elem);
        c->want = want;
        c->want_def = want_def;
        return c;
    }
};

/*
 * `cast<T>(x)` (plans/cast.md): `x` converted to exactly the type T, at run
 * time - cast_value (types/cast.cpp.h), which every engine calls. T is
 * complete (the parser refuses a bare `array` / `dict` anywhere in it) and
 * interned, so it outlives the AST like a container's own type (Q2).
 */
class CastExpr final: public Construct {

public:

    unique_ptr<Construct> elem;         /* x */
    const TypeAnnot *to = nullptr;      /* T, interned (annot_intern) */
    /* Hole 2: not a conversion the program wrote but a CHECK the
     * inferencer put around a value it saw only through `dyn`, where that
     * value lands in a place that keeps it without looking - a function's
     * result, a literal's element (Inferencer::none_check): the value must
     * fit `fit` (a `dyn` is never none) and is yielded unchanged. `to` is
     * then that place's type. Every engine checks it as a store's fit
     * (check_fit_loc; CheckFitV on the value's slot) - and being part of
     * the expression, it survives every inlining. */
    std::shared_ptr<const FitSpec> fit;

    CastExpr() : Construct("CastExpr", false, ConstructType::cast) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<CastExpr>();
        copy_base_fields(*c);
        c->elem = clone_as(elem);
        c->to = to;
        c->fit = fit;
        return c;
    }
};

/* The ternary conditional `cond ? thenExpr : elseExpr` (a value expression;
 * short-circuits - only the taken branch is evaluated). */
class TernaryExpr final: public Construct {

public:

    unique_ptr<Construct> condExpr;
    unique_ptr<Construct> thenExpr;
    unique_ptr<Construct> elseExpr;

    TernaryExpr()
        : Construct("TernaryExpr", false, ConstructType::ternary) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<TernaryExpr>();
        copy_base_fields(*c);
        c->condExpr = clone_as(condExpr);
        c->thenExpr = clone_as(thenExpr);
        c->elseExpr = clone_as(elseExpr);
        return c;
    }
};

/* Null-coalescing `lhs ?? rhs`: lhs if it is not none, else rhs (rhs is only
 * evaluated when lhs is none). */
class CoalesceExpr final: public Construct {

public:

    unique_ptr<Construct> lhs;
    unique_ptr<Construct> rhs;

    CoalesceExpr()
        : Construct("CoalesceExpr", false, ConstructType::coalesce) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<CoalesceExpr>();
        copy_base_fields(*c);
        c->lhs = clone_as(lhs);
        c->rhs = clone_as(rhs);
        return c;
    }
};

class ForStmt final: public Construct {

public:

    unique_ptr<Construct> init;
    unique_ptr<Construct> cond;
    unique_ptr<Construct> inc;
    unique_ptr<Construct> body;
    /* No condition, or a constant the parser found true: WhileStmt's */
    bool cond_true = false;

    ForStmt() : Construct("ForStmt", false, ConstructType::for_stmt) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<ForStmt>();
        copy_base_fields(*c);
        c->init = clone_as(init);
        c->cond = clone_as(cond);
        c->inc = clone_as(inc);
        c->body = clone_as(body);
        c->cond_true = cond_true;
        return c;
    }
};

/*
 * Specialized counted loop, emitted by specialize_types for the four hottest
 * `for` forms when `i` is a resolved int slot and `bound`/`step` are provably
 * immutable within the loop:
 *   for (var i = start; i <  bound; i += step)   (cmp_op = lt, ascending)
 *   for (var i = start; i <= bound; i += step)   (cmp_op = le, ascending)
 *   for (var i = start; i >= bound; i -= step)   (cmp_op = ge, descending)
 *   for (var i = start; i >  bound; i -= step)   (cmp_op = gt, descending)
 * `bound` and `step` are evaluated ONCE (cached as raw `int_type`), then the
 * condition test and the increment run as plain C on the slot's int - no
 * interpreter dispatch per iteration. `step` is null for the `i++`/`i--` form
 * (step == 1). See `do_eval` (eval.cpp) and `try_for_range` (inferencer.cpp).
 */
class ForRangeStmt final: public Construct {

public:

    unique_ptr<Construct> init;   /* `var i = start` - declares the slot */
    unique_ptr<Construct> bound;  /* the loop-immutable bound expr */
    unique_ptr<Construct> step;   /* loop-immutable step expr, or null (== 1) */
    unique_ptr<Construct> body;
    int i_slot = 0;               /* the loop var's frame slot */
    Op cmp_op = Op::lt;           /* lt/le -> ascending; ge/gt -> descending */

    ForRangeStmt()
        : Construct("ForRangeStmt", false, ConstructType::for_range) { }
    EvalValue do_eval(EvalContext *ctx, bool rec = true) const override;
    void serialize(ostream &s, int level = 0) const override;

    unique_ptr<Construct> clone() const override {
        auto c = make_unique<ForRangeStmt>();
        copy_base_fields(*c);
        c->init = clone_as(init);
        c->bound = clone_as(bound);
        c->step = clone_as(step);
        c->body = clone_as(body);
        c->i_slot = i_slot;
        c->cmp_op = cmp_op;
        return c;
    }
};

/*
 * node_cast<T>(c) is dynamic_cast<T *>(c) for a node class whose tag NO
 * class outside its own subtree carries: a `final` class (its tag is its
 * alone), CallExpr (every class tagged `call` is a CallExpr), or one of
 * the two family bases, SingleChildConstruct and MultiOpConstruct (each
 * a contiguous tag range, NodeIs below). T may be const-qualified,
 * exactly as the dynamic_cast's target was; a class with no NodeTag entry
 * does not compile. It reads the tag instead of the
 * RTTI - the #102 conversion, for the forms that BIND the result.
 *
 * It also takes a fixed pile out of the coverage universe: dynamic_cast
 * tests its operand for null first, a branch gcov charged to every call
 * site, and almost every operand here cannot be null - about a thousand
 * elements no input could take (2026-11-11). The null test is ctag's now,
 * one per translation unit.
 *
 * The ML_CHECK proves every answer equals the dynamic_cast's in each
 * build that has assertions, so a wrong NodeTag row aborts by name.
 */
template <class T> struct NodeTag;   /* no row: not tag-castable */
#define ML_NODE_TAG(T, t)                                         \
    template <> struct NodeTag<T> {                               \
        static constexpr ConstructType tag = ConstructType::t;    \
    };
ML_NODE_TAG(LiteralInt, lit_int)
ML_NODE_TAG(LiteralBool, lit_bool)
ML_NODE_TAG(LiteralFloat, lit_float)
ML_NODE_TAG(LiteralNone, lit_none)
ML_NODE_TAG(NopConstruct, nop)
ML_NODE_TAG(LiteralStr, lit_str)
ML_NODE_TAG(LiteralArray, lit_arr)
ML_NODE_TAG(LiteralObj, lit_obj)
ML_NODE_TAG(LiteralDictKVPair, lit_dict_kv)
ML_NODE_TAG(LiteralDict, lit_dict)
ML_NODE_TAG(Identifier, id)
ML_NODE_TAG(ExprList, expr_list)
ML_NODE_TAG(IdList, idlist)
ML_NODE_TAG(CallExpr, call)
ML_NODE_TAG(InlinedCallExpr, inlined_call)
ML_NODE_TAG(Expr01, expr01)
ML_NODE_TAG(Expr02, expr02)
ML_NODE_TAG(Expr03, expr03)
ML_NODE_TAG(Expr04, expr04)
ML_NODE_TAG(Expr05, expr05)
ML_NODE_TAG(Expr06, expr06)
ML_NODE_TAG(Expr07, expr07)
ML_NODE_TAG(Expr08, expr08)
ML_NODE_TAG(Expr09, expr09)
ML_NODE_TAG(Expr10, expr10)
ML_NODE_TAG(Expr11, expr11)
ML_NODE_TAG(Expr12, expr12)
ML_NODE_TAG(TypedScalarExpr, typed_scalar)
ML_NODE_TAG(Expr14, expr14)
ML_NODE_TAG(IfStmt, if_stmt)
ML_NODE_TAG(Block, block)
ML_NODE_TAG(BreakStmt, brk)
ML_NODE_TAG(ContinueStmt, cont)
ML_NODE_TAG(ReturnStmt, ret)
ML_NODE_TAG(WhileStmt, while_stmt)
ML_NODE_TAG(FuncDeclStmt, func_decl)
ML_NODE_TAG(StructDeclStmt, struct_decl)
ML_NODE_TAG(Subscript, subscript)
ML_NODE_TAG(Slice, slice)
ML_NODE_TAG(TryCatchStmt, try_catch)
ML_NODE_TAG(RethrowStmt, rethrow)
ML_NODE_TAG(ThrowStmt, throw_stmt)
ML_NODE_TAG(ForeachStmt, foreach_stmt)
ML_NODE_TAG(MemberExpr, member)
ML_NODE_TAG(IncDecExpr, incdec)
ML_NODE_TAG(DerefExpr, deref)
ML_NODE_TAG(CastExpr, cast)
ML_NODE_TAG(TernaryExpr, ternary)
ML_NODE_TAG(CoalesceExpr, coalesce)
ML_NODE_TAG(ForStmt, for_stmt)
ML_NODE_TAG(ForRangeStmt, for_range)
#undef ML_NODE_TAG

/*
 * Is a node of tag `c` a U? Its own tag for a NodeTag class; for the two
 * family BASES, the CONTIGUOUS tag range their subtree is (ConstructType
 * lists each family together for exactly this) - so node_cast serves
 * `node_cast<const MultiOpConstruct>(e)` as well, with no dynamic_cast.
 */
template <class U> struct NodeIs {
    static bool in(ConstructType c) { return c == NodeTag<U>::tag; }
};
template <> struct NodeIs<SingleChildConstruct> {
    static bool in(ConstructType c) { return is_single_ct(c); }
};
template <> struct NodeIs<MultiOpConstruct> {
    static bool in(ConstructType c) { return is_multiop_ct(c); }
};

template <class T, class C>
static inline T *node_cast(C *c)
{
    typedef typename std::remove_const<T>::type U;
    typedef typename std::conditional<std::is_const<C>::value,
                                      const Construct, Construct>::type B;
    static_assert(std::is_final<U>::value || std::is_same<U, CallExpr>::value
                  || std::is_same<U, SingleChildConstruct>::value
                  || std::is_same<U, MultiOpConstruct>::value,
                  "node_cast: the tag must name T's whole subtree");
    B *b = c;
    T *r = NodeIs<U>::in(ctag(b)) ? static_cast<T *>(b) : nullptr;
    ML_CHECK(r == dynamic_cast<T *>(b));
    return r;
}

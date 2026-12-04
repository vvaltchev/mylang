/* SPDX-License-Identifier: BSD-2-Clause */

#include "statictype.h"
#include <algorithm>
#include "uniqueid.h"
#include "defs.h"       /* ML_CHECK */

/*
 * M0 of the type-inference feature: the static-type lattice and its operations.
 * See statictype.h for the data model and plans/archived/type-inference.md sections 2 &
 * 4 for the rules these implement.
 */

/* ---------------- StaticTypeArena: allocation & ground singletons
    --------------- */

StaticTypeArena::StaticTypeArena()
{
    for (int o = 0; o < 2; o++) {
        g_bool[o]  = alloc(StaticTypeKind::Bool);      g_bool[o]->opt  = o;
        g_int[o]   = alloc(StaticTypeKind::Int);       g_int[o]->opt   = o;
        g_float[o] = alloc(StaticTypeKind::Float);     g_float[o]->opt = o;
        g_str[o]   = alloc(StaticTypeKind::Str);       g_str[o]->opt   = o;
        g_exc[o]   = alloc(StaticTypeKind::Exception); g_exc[o]->opt   = o;
    }

    g_none = alloc(StaticTypeKind::None);
    g_dyn[0] = alloc(StaticTypeKind::Dyn);
    g_dyn[1] = alloc(StaticTypeKind::Dyn);  g_dyn[1]->opt = true;
}

StaticTypeRef StaticTypeArena::alloc(StaticTypeKind k)
{
    nodes.push_back(std::make_unique<StaticType>(k));
    return nodes.back().get();
}

StaticTypeRef StaticTypeArena::ground(StaticTypeKind k, bool opt)
{
    const int i = opt ? 1 : 0;

    switch (k) {
        case StaticTypeKind::Bool:      return g_bool[i];
        case StaticTypeKind::Int:       return g_int[i];
        case StaticTypeKind::Float:     return g_float[i];
        case StaticTypeKind::Str:       return g_str[i];
        case StaticTypeKind::Exception: return g_exc[i];
        case StaticTypeKind::Dyn:       return g_dyn[i];   /* dyn / opt dyn */
        default:                 return nullptr;   /* not a cached ground */
    }
}

StaticTypeRef StaticTypeArena::fresh_var()
{
    return alloc(StaticTypeKind::Unknown);
}

StaticTypeRef StaticTypeArena::array_of(StaticTypeRef elem, bool opt)
{
    /* a structural
        type's components are always real StaticTypeRefs (Unknown at worst,
     * never null) - a null would null-deref in resolve/join/equal/to_string */
    ML_CHECK(elem != nullptr);
    StaticTypeRef t = alloc(StaticTypeKind::Array);
    t->elem = elem;
    t->opt = opt;
    return t;
}

StaticTypeRef StaticTypeArena::box_of(StaticTypeRef elem, bool opt)
{
    ML_CHECK(elem != nullptr);
    StaticTypeRef t = alloc(StaticTypeKind::Box);
    t->elem = elem;
    t->opt = opt;
    return t;
}

StaticTypeRef StaticTypeArena::dict_of(StaticTypeRef key, StaticTypeRef val,
    bool opt)
{
    ML_CHECK(key != nullptr && val != nullptr);
    StaticTypeRef t = alloc(StaticTypeKind::Dict);
    t->key = key;
    t->val = val;
    t->opt = opt;
    return t;
}

StaticTypeRef StaticTypeArena::struct_ty(const void *def, const UniqueId
    *name, bool opt)
{
    StaticTypeRef t = alloc(StaticTypeKind::Struct);
    t->struct_def = def;            /* nominal identity (the StructTypeDef*) */
    t->struct_name = name;
    t->opt = opt;
    return t;
}

StaticTypeRef StaticTypeArena::func_of(std::vector<StaticTypeRef> params,
                         std::vector<bool> param_opt,
                         StaticTypeRef ret,
                         bool opt)
{
    ML_CHECK(ret != nullptr);
    /* one opt flag per param, so a call's nullability check can't index OOB */
    ML_CHECK(param_opt.size() == params.size());
    StaticTypeRef t = alloc(StaticTypeKind::Func);
    t->params = std::move(params);
    t->param_opt = std::move(param_opt);
    t->ret = ret;
    t->opt = opt;
    return t;
}

StaticTypeRef StaticTypeArena::with_opt(StaticTypeRef t, bool optflag)
{
    t = static_type_resolve(t);

    /* none is inherently nullable, and an unbound variable carries its
     * nullability only once it is resolved. dyn, however, CAN carry an opt bit
     * (Phase B: nullability is orthogonal to dyn - `dyn` vs `opt dyn`). */
    if (t->kind == StaticTypeKind::None || t->kind == StaticTypeKind::Unknown)
        return t;

    if (t->opt == optflag)
        return t;

    switch (t->kind) {
        case StaticTypeKind::Bool:
        case StaticTypeKind::Int:
        case StaticTypeKind::Float:
        case StaticTypeKind::Str:
        case StaticTypeKind::Exception:
        case StaticTypeKind::Dyn:
            return ground(t->kind, optflag);
        default:
            break;
    }

    StaticTypeRef c = alloc(t->kind);
    c->opt = optflag;
    c->elem = t->elem;
    c->key = t->key;
    c->val = t->val;
    c->params = t->params;
    c->param_opt = t->param_opt;
    c->ret = t->ret;
    c->struct_def = t->struct_def;
    c->struct_name = t->struct_name;
    return c;
}

/* ----------------------------- resolve ----------------------------------- */

StaticTypeRef static_type_resolve(StaticTypeRef t)
{
    if (!t)
        return t;

    StaticTypeRef r = t;
    while (r->kind == StaticTypeKind::Unknown && r->link)
        r = r->link;

    /* path compression */
    while (t->kind == StaticTypeKind::Unknown && t->link && t->link != r) {
        StaticTypeRef next = t->link;
        t->link = r;
        t = next;
    }

    /* the representative is a proper root: a concrete kind, or an unbound var
     * (no link). If this fails the union-find graph has a cycle. */
    ML_CHECK(r && (r->kind != StaticTypeKind::Unknown || !r->link));
    return r;
}

/* ------------------------------ equality --------------------------------- */

bool static_type_equal(StaticTypeRef a, StaticTypeRef b)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);

    if (a == b)
        return true;

    if (a->kind != b->kind || a->opt != b->opt)
        return false;

    switch (a->kind) {

        case StaticTypeKind::Unknown:
            return false;                 /* distinct unbound variables */

        case StaticTypeKind::Array:
        case StaticTypeKind::Box:
            return static_type_equal(a->elem, b->elem);

        case StaticTypeKind::Dict:
            return static_type_equal(a->key, b->key) &&
                static_type_equal(a->val, b->val);

        case StaticTypeKind::Func:
            if (a->params.size() != b->params.size())
                return false;
            if (a->param_opt != b->param_opt)
                return false;
            for (size_t i = 0; i < a->params.size(); i++)
                if (!static_type_equal(a->params[i], b->params[i]))
                    return false;
            return static_type_equal(a->ret, b->ret);

        case StaticTypeKind::Struct:
            return a->struct_def == b->struct_def;

        default:
            return true;                  /* grounds with matching kind+opt */
    }
}

/* ------------------------------- unify ----------------------------------- */

static bool static_type_occurs(StaticTypeRef var, StaticTypeRef t)
{
    t = static_type_resolve(t);

    if (t == var)
        return true;

    switch (t->kind) {
        case StaticTypeKind::Array:
        case StaticTypeKind::Box:
            return static_type_occurs(var, t->elem);
        case StaticTypeKind::Dict:
            return static_type_occurs(var, t->key) || static_type_occurs(var,
                t->val);
        case StaticTypeKind::Func:
            for (StaticTypeRef p : t->params)
                if (static_type_occurs(var, p))
                    return true;
            return static_type_occurs(var, t->ret);
        default:
            return false;
    }
}

bool static_type_unify(StaticTypeRef a, StaticTypeRef b)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);

    if (a == b)
        return true;

    if (a->kind == StaticTypeKind::Unknown) {
        if (static_type_occurs(a, b))
            return false;                 /* infinite type */
        a->link = b;
        return true;
    }

    if (b->kind == StaticTypeKind::Unknown) {
        if (static_type_occurs(b, a))
            return false;
        b->link = a;
        return true;
    }

    /* unify is strict equality: no promotion, opt must match (promotion and
     * nullability widening are the job of assignable()/join(), not unify()). */
    if (a->kind != b->kind || a->opt != b->opt)
        return false;

    switch (a->kind) {

        case StaticTypeKind::Array:
        case StaticTypeKind::Box:
            return static_type_unify(a->elem, b->elem);

        case StaticTypeKind::Dict:
            return static_type_unify(a->key, b->key) &&
                static_type_unify(a->val, b->val);

        case StaticTypeKind::Func:
            if (a->params.size() != b->params.size())
                return false;
            if (a->param_opt != b->param_opt)
                return false;
            for (size_t i = 0; i < a->params.size(); i++)
                if (!static_type_unify(a->params[i], b->params[i]))
                    return false;
            return static_type_unify(a->ret, b->ret);

        case StaticTypeKind::Struct:
            return a->struct_def == b->struct_def;

        default:
            return true;
    }
}

/* ---------------------------- assignable --------------------------------- */

/* Two container component types are compatible for assignment when they are
 * equal, or when either is None (unfilled: an empty container - the bottom
 * element type - fits any array<T>). Rule 1 (plans/strict-container-
 * types.md): container types are EXACT - a `dyn` component is a type of
 * its own, so an array<int> is not an array<dyn> (a store of a string
 * through the second name would land in the first's int storage), nor
 * the reverse. */
static bool static_type_elem_compat(StaticTypeRef a, StaticTypeRef b)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);
    if (a->kind == StaticTypeKind::None || b->kind == StaticTypeKind::None)
        return true;
    return static_type_equal(a, b);
}

/*
 * The SIGNATURE analogue, for one component of a function type (a param or
 * the return). Same tolerant invariance as the container rule above, plus
 * one more escape: **Unknown defers too**.
 *
 * That extra case is the whole reason deep function subtyping was
 * deferred before (see the Func arm below). A callback's own param/return
 * types are THEMSELVES inferred, and the fixpoint may not have pinned them
 * at the moment some other symbol's assignment is checked - so demanding
 * equality against an un-pinned component would refuse ordinary
 * higher-order code for a reason that is inference ORDER, not a real type
 * mismatch. Deferring on Unknown means the check only ever fires between
 * two SETTLED concrete types, which is exactly the case it exists for.
 * (`dyn` defers as the declared variant escape hatch: a `dyn`-typed
 * component opts that position out, as everywhere else.)
 */
static bool static_type_sig_compat(StaticTypeRef a, StaticTypeRef b)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);
    if (a->kind == StaticTypeKind::Unknown ||
        b->kind == StaticTypeKind::Unknown ||
        a->kind == StaticTypeKind::None || b->kind == StaticTypeKind::None ||
        a->kind == StaticTypeKind::Dyn  || b->kind == StaticTypeKind::Dyn)
        return true;
    return static_type_equal(a, b);
}

static bool static_type_same_underlying(StaticTypeRef a, StaticTypeRef b)
{
    if (a->kind != b->kind)
        return false;

    switch (a->kind) {

        case StaticTypeKind::Array:
            return static_type_elem_compat(a->elem, b->elem);

        case StaticTypeKind::Box:
            /* invariant, as a reference must be (a box<int> stored where a
             * box<float> is expected would hold an int a float reader
             * finds); an unsettled element defers */
            return static_type_sig_compat(a->elem, b->elem);

        case StaticTypeKind::Dict:
            return static_type_elem_compat(a->key, b->key) &&
                   static_type_elem_compat(a->val, b->val);

        case StaticTypeKind::Func:
            /*
             * Assignability between function types checks the ARITY and
             * every SETTLED signature component (option B, 2026-08-12).
             * It used to check arity ALONE, which made a function type a
             * promise the runtime did not keep:
             *
             *     func a(int k) { return k; }
             *     func b(int k) { return 2.5; }
             *     var g = a; g = b;        # was ACCEPTED
             *     var s = 0; s = s + g(1); # -> s = 2.500000
             *
             * `g` is inferred `func(int)->int`, so every consumer of
             * `g(1)` - the inferencer, M8, the JIT's unboxed tiers - is
             * entitled to treat the result as an int, and none of them
             * could. That is why a typed call-result tier (H4) was not
             * implementable soundly without a per-call runtime guard.
             * Checking the signature here makes the static type a real
             * guarantee instead, once, for every consumer.
             *
             * The check is TOLERANT invariance (static_type_sig_compat):
             * an Unknown / None / dyn component DEFERS. That answers the
             * objection this comment used to record - a callback's own
             * param/return types are themselves inferred, so a strict
             * rule would fire on inference ORDER (`apply(sq, i)`) rather
             * than on a mismatch. Only two settled concretes can refuse.
             * `param_opt` is deliberately NOT compared: opt-ness governs
             * call arity, which check_call already enforces per site.
             */
            if (a->params.size() != b->params.size())
                return false;
            for (size_t i = 0; i < a->params.size(); i++)
                if (!static_type_sig_compat(a->params[i], b->params[i]))
                    return false;
            return static_type_sig_compat(a->ret, b->ret);

        case StaticTypeKind::Struct:
            return a->struct_def == b->struct_def;

        default:
            return true;                  /* Int/Float/Str/Exception */
    }
}

bool static_type_assignable(StaticTypeRef src, StaticTypeRef dst)
{
    src = static_type_resolve(src);
    dst = static_type_resolve(dst);

    if (src == dst)
        return true;

    /* anything fits dyn - but rule 3 (plans/strict-container-types.md):
     * a `dyn` never holds none, so a value that may be none fits only a
     * `dyn?` */
    if (dst->kind == StaticTypeKind::Dyn)
        return dst->opt || !(src->opt || src->kind == StaticTypeKind::None);

    if (src->kind == StaticTypeKind::Dyn)
        return false;                     /* dyn does not implicitly narrow */

    /* An unconstrained variable on either side: defer to constraint solving. */
    if (src->kind == StaticTypeKind::Unknown || dst->kind ==
        StaticTypeKind::Unknown)
        return true;

    if (src->kind == StaticTypeKind::None)
        return dst->opt || dst->kind == StaticTypeKind::None;

    if (src->opt && !dst->opt)
        return false;                     /* maybe-none into a non-null slot */

    if (static_type_same_underlying(src, dst))
        return true;

    /* The numeric promotion chain: bool <= int <= float. */
    if (src->kind == StaticTypeKind::Int && dst->kind == StaticTypeKind::Float)
        return true;
    if (src->kind == StaticTypeKind::Bool &&
        (dst->kind == StaticTypeKind::Int || dst->kind ==
            StaticTypeKind::Float))
        return true;

    return false;
}

/* -------------------------------- join ----------------------------------- */

StaticTypeRef StaticTypeArena::join(StaticTypeRef a, StaticTypeRef b)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);

    if (static_type_equal(a, b))
        return a;

    if (a->kind == StaticTypeKind::Dyn || b->kind == StaticTypeKind::Dyn) {
        /* Nullability is orthogonal to dyn (Phase B): collapsing a mix to dyn
         * keeps the opt bit, so `dyn | none` / `dyn | opt T` is `opt dyn`. */
        return with_opt(g_dyn[0],
                        a->opt || b->opt ||
                        a->kind == StaticTypeKind::None ||
                        b->kind == StaticTypeKind::None);
    }

    if (a->kind == StaticTypeKind::Unknown)
        return b;
    if (b->kind == StaticTypeKind::Unknown)
        return a;

    if (a->kind == StaticTypeKind::None)
        return with_opt(b, true);
    if (b->kind == StaticTypeKind::None)
        return with_opt(a, true);

    const bool anyopt = a->opt || b->opt;

    /* Numeric promotion chain bool < int < float: the join climbs to the
     * higher-ranked numeric kind. join(bool,int)=int, join(int,float)=float,
     * join(bool,bool)=bool (distinct opt reaches here). */
    auto num_rank = [](StaticTypeKind k) -> int {
        switch (k) {
            case StaticTypeKind::Bool:  return 0;
            case StaticTypeKind::Int:   return 1;
            case StaticTypeKind::Float: return 2;
            default:             return -1;
        }
    };

    const int ar = num_rank(a->kind);
    const int br = num_rank(b->kind);

    if (ar >= 0 && br >= 0) {
        const int r = ar > br ? ar : br;
        const StaticTypeKind k = r == 2 ? StaticTypeKind::Float
                        : r == 1 ? StaticTypeKind::Int
                                 : StaticTypeKind::Bool;
        return ground(k, anyopt);
    }

    if (a->kind != b->kind)
        return nullptr;                   /* irreconcilable conflict */

    switch (a->kind) {

        case StaticTypeKind::Str:
        case StaticTypeKind::Exception:
            return ground(a->kind, anyopt);

        case StaticTypeKind::Array: {
            /* (a conflict is a `dyn` element: component_join) */
            return array_of(join_elem(a->elem, b->elem), anyopt);
        }

        case StaticTypeKind::Dict: {
            return dict_of(join_elem(a->key, b->key),
                           join_elem(a->val, b->val), anyopt);
        }

        case StaticTypeKind::Func: {
            /* Same arity: join componentwise (Unknown children fill in) so a
             * func-valued var assigned the "same" function across fixpoint
             * rounds does not spuriously conflict. Different arity: a real
             * conflict. */
            if (a->params.size() != b->params.size()) {
                return nullptr;
            }
            /*
             * ...and a SETTLED signature MISMATCH is a real conflict too
             * (option B, 2026-08-12). This arm used to let mixed concretes
             * "fall to dyn" - the `rj ? rj : g_dyn[0]` below - which
             * silently widened a genuine disagreement into a variant:
             *
             *     func a(int k) { return k; }
             *     func b(int k) { return 2.5; }
             *     var g = a; g = b;      # joined ret int|float -> float
             *
             * so `g` ended up with a signature NEITHER function has, and
             * `g(1)`'s static type was a promise the runtime did not keep.
             * The tightened assignable() alone could not catch this,
             * because a REASSIGNMENT contributes through the fixpoint's
             * join, not through assignable. Both doors had to be closed.
             *
             * Deferring on an unsettled component (static_type_sig_compat)
             * is what keeps the fixpoint's own rounds from tripping it -
             * see that helper for why Unknown must defer.
             */
            for (size_t i = 0; i < a->params.size(); i++)
                if (!static_type_sig_compat(a->params[i], b->params[i])) {
                    return nullptr;
                }
            if (!static_type_sig_compat(a->ret, b->ret)) {
                return nullptr;
            }
            std::vector<StaticTypeRef> ps;
            std::vector<bool> popt;
            for (size_t i = 0; i < a->params.size(); i++) {
                StaticTypeRef pj = join(a->params[i], b->params[i]);
                ps.push_back(pj ? pj : g_dyn[0]);
                popt.push_back((i < a->param_opt.size() && a->param_opt[i]) ||
                               (i < b->param_opt.size() && b->param_opt[i]));
            }
            StaticTypeRef rj = join(a->ret, b->ret);
            return func_of(ps, popt, rj ? rj : g_dyn[0], anyopt);
        }

        case StaticTypeKind::Struct:
            /* nominal: the same struct or class joins to itself, with
             * either side's nullability (`c ? P(1) : mp` with a `P?` mp
             * is a `P?`, as `c ? 1 : mi` is an `int?`) - two equal types
             * returned above, so here they differ in `opt` alone. Two
             * different structs are a conflict. */
            if (a->struct_def != b->struct_def)
                return nullptr;
            return struct_ty(a->struct_def, a->struct_name, anyopt);

        case StaticTypeKind::Box: {
            /* invariant: no numeric climb inside a box; an unsettled
             * element takes the other's */
            const StaticTypeRef ea = static_type_resolve(a->elem);
            const StaticTypeRef eb = static_type_resolve(b->elem);
            if (ea->kind == StaticTypeKind::Unknown)
                return box_of(eb, anyopt);
            if (eb->kind == StaticTypeKind::Unknown
                || static_type_equal(ea, eb))
                return box_of(ea, anyopt);
            return nullptr;
        }

        default:
            return nullptr;
    }
}

StaticTypeRef StaticTypeArena::mixed(StaticTypeRef a, StaticTypeRef b) noexcept
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);
    /* (never a bare `none`: a join with none does not fail - it makes
     * the other side nullable) */
    ML_CHECK(a->kind != StaticTypeKind::None
             && b->kind != StaticTypeKind::None);
    return g_dyn[a->opt || b->opt];
}

StaticTypeRef StaticTypeArena::join_elem(StaticTypeRef a, StaticTypeRef b)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);
    if (a->kind == StaticTypeKind::None)
        return b;                 /* absorbed: an uninitialized/none slot */
    if (b->kind == StaticTypeKind::None)
        return a;
    return component_join(a, b);
}

/*
 * Do two container types have the same SHAPE, so a component may hold
 * either: equal at every level, but a component still unfilled (`none`,
 * an empty literal's) or not settled yet matches anything. `top` is the
 * component itself, whose own nullability may differ (`[[1], none]` is an
 * array<array<int>?>); below it a `?` is part of the type.
 */
static bool same_container_shape(StaticTypeRef a, StaticTypeRef b, bool top)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);
    if (a->kind == StaticTypeKind::Unknown || b->kind == StaticTypeKind::Unknown
        || a->kind == StaticTypeKind::None || b->kind == StaticTypeKind::None)
        return true;
    if (a->kind != b->kind || (!top && a->opt != b->opt))
        return false;
    switch (a->kind) {
        case StaticTypeKind::Array:
            return same_container_shape(a->elem, b->elem, false);
        case StaticTypeKind::Dict:
            return same_container_shape(a->key, b->key, false)
                && same_container_shape(a->val, b->val, false);
        case StaticTypeKind::Struct:
            return a->struct_def == b->struct_def;
        case StaticTypeKind::Box:
            /* (an element never climbs inside a box; one not settled yet
             * matches, as join's does) */
            return same_container_shape(a->elem, b->elem, false);
        case StaticTypeKind::Func:
            /* (an unsettled signature component defers, as join does) */
            if (a->params.size() != b->params.size())
                return false;
            for (size_t i = 0; i < a->params.size(); i++)
                if (!static_type_sig_compat(a->params[i], b->params[i]))
                    return false;
            return static_type_sig_compat(a->ret, b->ret);
        default:
            return true;                    /* the same scalar kind */
    }
}

StaticTypeRef StaticTypeArena::component_join(StaticTypeRef a, StaticTypeRef b)
{
    a = static_type_resolve(a);
    b = static_type_resolve(b);
    const auto container = [](StaticTypeRef t) {
        return t->kind == StaticTypeKind::Array
            || t->kind == StaticTypeKind::Dict;
    };
    if (container(a) && container(b) && !same_container_shape(a, b, true))
        return mixed(a, b);
    StaticTypeRef j = join(a, b);
    return j ? j : mixed(a, b);
}

StaticTypeRef StaticTypeArena::fill_unfilled(StaticTypeRef t)
{
    t = static_type_resolve(t);
    auto comp = [&](StaticTypeRef c) {
        c = static_type_resolve(c);
        return c->kind == StaticTypeKind::None ? g_dyn[0] : fill_unfilled(c);
    };

    if (t->kind == StaticTypeKind::Array && t->elem) {
        StaticTypeRef e = comp(t->elem);
        return e == static_type_resolve(t->elem) ? t : array_of(e, t->opt);
    }
    if (t->kind == StaticTypeKind::Dict && t->key && t->val) {
        StaticTypeRef k = comp(t->key);
        StaticTypeRef v = comp(t->val);
        if (k == static_type_resolve(t->key)
                && v == static_type_resolve(t->val))
            return t;
        return dict_of(k, v, t->opt);
    }
    return t;
}

/* ----------------------------- to_string --------------------------------- */

static std::string component_to_string(StaticTypeRef c)
{
    c = static_type_resolve(c);
    return c->kind == StaticTypeKind::None ? "dyn" : static_type_to_string(c);
}

std::string static_type_to_string(StaticTypeRef t)
{
    t = static_type_resolve(t);

    /* Nullability renders as a `?` SUFFIX (Kotlin/Swift style): `int?`, `dyn?`,
     * `array<int>?`, `array<int?>` - the `?` binds to the type it follows, so
     * it composes at every level. */
    const std::string q = (t->opt && t->kind != StaticTypeKind::None) ? "?" :
        "";

    switch (t->kind) {

        case StaticTypeKind::Unknown:   return "?";
        case StaticTypeKind::None:      return "none";
        case StaticTypeKind::Bool:      return "bool" + q;
        case StaticTypeKind::Int:       return "int" + q;
        case StaticTypeKind::Float:     return "float" + q;
        case StaticTypeKind::Str:       return "str" + q;
        case StaticTypeKind::Exception: return "exception" + q;
        case StaticTypeKind::Dyn:       return "dyn" + q;   /* `dyn` / `dyn?` */

        /* an UNFILLED component (`none`: `[]`, `{}`, array(N)) is the
         * `dyn` a reader of it finalizes to (Inferencer::component_read) */
        case StaticTypeKind::Array:
            return "array<" + component_to_string(t->elem) + ">" + q;

        case StaticTypeKind::Box:
            return "box<" + static_type_to_string(t->elem) + ">" + q;

        case StaticTypeKind::Dict:
            return "dict<" + component_to_string(t->key) + "," +
                   component_to_string(t->val) + ">" + q;

        case StaticTypeKind::Func: {
            std::string r = "func(";
            for (size_t i = 0; i < t->params.size(); i++) {
                if (i)
                    r += ",";
                std::string p = static_type_to_string(t->params[i]);
                /* mark an opt param with `?` (unless the param type already
                 * carries it, to avoid `str??`) */
                if (i < t->param_opt.size() && t->param_opt[i] &&
                    (p.empty() || p.back() != '?'))
                    p += "?";
                r += p;
            }
            r += ")->" + static_type_to_string(t->ret);
            return r + q;
        }

        case StaticTypeKind::Struct:
            return (t->struct_name ? std::string(t->struct_name->val)
                                   : std::string("struct")) + q;
    }

    return q;
}

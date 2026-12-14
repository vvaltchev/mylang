/* SPDX-License-Identifier: BSD-2-Clause */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct VmProgram;

/*
 * The `.myv` STORED-BYTECODE format (plans/archived/myv-serializer.md) - the endgame
 * artifact of the zero-AST campaign: `mylang -c file.my` writes a binary the
 * interpreter runs with NO source, NO parse, NO optimizer passes.
 *
 * ONLY the bytecode VM image is stored - never native code: the AOT tier
 * re-runs at LOAD time (jit_compile_chunk over the loaded chunks), so a
 * `.myv` is portable across machines and the JIT's own evolution. Serializing
 * fragments would need a relocating linker (library + own-text addresses
 * differ per run) - a deliberate later increment.
 *
 * The write and read of each record live ADJACENT in serialize.cpp so the
 * pair cannot drift; ANY format change must bump MYV_FORMAT_VERSION in the
 * same commit.
 */
constexpr unsigned MYV_FORMAT_VERSION = 50;   /* v50: a FitSpec's place
                                                 may be 5, a function's
                                                 result (hole 2);
                                                 v49: a BuiltinCall's
                                                 `ct_src` and MapFilterV's
                                                 target2 bit 3 (hole 1: a
                                                 builder over a source
                                                 seen through `dyn` takes
                                                 its type from it);
                                                 v48: a ctype may hold
                                                 an UNFILLED (`none`)
                                                 component (#80);
                                                 v47: InstanceSelectV
                                                 (rule 8.2 - a closure
                                                 instance's call);
                                                 v46: a container or
                                                 box field must carry
                                                 its annot (rule 5);
                                                 v45: CastV and a
                                                 chunk's cast_types pool;
                                                 v44: the program's
                                                 `typed` byte (Q2
                                                 increment 3);
                                                 v43: a container's
                                                 own type (Q2) on each
                                                 array / dict value, a
                                                 chunk's ctypes pool, a
                                                 builtin call's ctype;
                                                 an annotation may name
                                                 a reflection struct;
                                                 v42: a catch type's
                                                 struct index;
                                                 v41: a LiteralObj
                                                 loses its arr_hint and
                                                 arr_hint_struct (the
                                                 value is stored in its
                                                 storage);
                                                 v40: a NATIVE struct
                                                 instance (value tag
                                                 12, a folded type());
                                                 v39: a builtin VALUE
                                                 (value tag 11);
                                                 v38: a HandlerSite's
                                                 chain replaces
                                                 has_rethrow;
                                                 v37: a Field's annot
                                                 and a Param's fit (a
                                                 TypeAnnot record);
                                                 v36: a Param's
                                                 sig_type (signature()'s
                                                 annotation text);
                                                 v35: FieldKind
                                                 f_box, DeclType box and
                                                 two appended opcodes
                                                 (LoadBoxV, StoreBoxV);
                                                 v34: the array
                                                 storage kind objs (the
                                                 flat class storage) and
                                                 ArrHint flat_c;
                                                 v33: a StructDef
                                                 record's is_class flag,
                                                 the `cls` value record
                                                 (a class instance and
                                                 its identity);
                                                 v32: BuiltinCall and
                                                 CallSite gain a step
                                                 list (the chain forms
                                                 of #32), CallSite's
                                                 arg0 form `chain`;
                                                 v31: ThrowKind loses
                                                 rebind_builtin and
                                                 rebind_const (bad_args
                                                 is 2);
                                                 v30: IncDecChainV's
                                                 root kind 3 (an rvalue
                                                 root) is gone;
                                                 v29: the APPENDED
                                                 CheckNoneArgsV opcode;
                                                 v28: IncDecSite gains
                                                 bstart / bend; v27:
                                                 IncDecChain loses
                                                 allow_flat / allow_pod;
                                                 v26: the APPENDED
                                                 UnpackLenCheck opcode;
                                                 v25: a spliced
                                                 MakeClosureV's `a` is its
                                                 capture span (#97 inc 3);
                                                 v24: the closure-inlining
                                                 inline cache's three
                                                 APPENDED opcodes;
                                                 v23: MapFilterV's target2
                                                 carries the flat result
                                                 kind in bits 1-2 (#97 CB3);
                                                 v22: a third loc table
                                                 per chunk, `op_locs` (the
                                                 compound-operation
                                                 carets); v21: the foreach
                                                 shift guard's two
                                                 APPENDED opcodes */

/*
 * The stored SOURCE REFERENCE (v2). An image does NOT embed the source text -
 * it records WHERE the source was, plus a CRC32 + byte size that PROVE the
 * file found there is still the one that was compiled. So error carets cost
 * ~a hundred bytes instead of the whole program text, and an image whose
 * source is absent (shipped alone) still reports file/line/backtrace.
 *
 * `rel` is always non-empty when a reference exists, which is what makes an
 * image RELOCATABLE via `--source ROOT`: the root is the compile-time CWD
 * when the source lives under it, else the source's own directory.
 */
struct MyvSourceRef {
    std::string root;    /* the project root, absolute */
    std::string rel;     /* the source path relative to `root` */
    std::string abs;     /* the source's absolute path when compiled */
    uint32_t crc = 0;    /* CRC32 of the source bytes */
    uint64_t size = 0;   /* the source's byte size (a free pre-check) */
};

/* Read a whole file into `out`; false if it cannot be opened OR read (a
 * directory opens on POSIX and then fails every read). The script driver
 * reads its script through it too. */
bool read_file(const std::string &path, std::string &out);

/* Build the reference for `path` (reads the file to CRC it). A missing /
 * unreadable file yields an EMPTY reference (`abs` empty) - the caller has
 * already read the source, so this cannot normally fail. */
MyvSourceRef myv_source_ref(const std::string &path);

/* What the loader resolved for error rendering. */
struct MyvSource {
    std::vector<std::string> lines;  /* the TEXT; empty => plain errors */
    std::string name;                /* the path to NAME in errors ("" none) */
    std::string warning;             /* non-empty => print it to stderr */
};

/* How to look for the source of an image being loaded. */
struct MyvLoadOpts {
    std::string root;    /* --source ROOT: resolve `rel` under THIS root
                          * instead of the stored root / absolute path */
    bool force = false;  /* -f/--force: use the file even when the CRC32
                          * says it changed (the warning is printed anyway) */
};

/* Write `prog` to `path`. An EMPTY `src` (no `abs`) stores no reference at
 * all - the --strip-source mode, which also keeps local paths out of the
 * image. Throws a plain Exception on an I/O error or an unserializable
 * value (loud, never silent). */
void myv_write(const VmProgram &prog, const std::string &path,
               const MyvSourceRef &src);

/* True iff `path` starts with the MYV magic - the loader is chosen by
 * CONTENT, not by extension. */
bool myv_is_image(const std::string &path);

/* Load `path` into a fresh VmProgram (the caller owns it and must keep it
 * alive for the whole run - exception payloads/backtraces reference its
 * descriptors and struct defs). `out_src` gets the source the reference
 * resolved to (see MyvSource / MyvLoadOpts). Throws a plain Exception
 * ("corrupt or incompatible .myv") on any structural problem. */
VmProgram myv_read(const std::string &path, MyvSource &out_src,
                   const MyvLoadOpts &opts = MyvLoadOpts());

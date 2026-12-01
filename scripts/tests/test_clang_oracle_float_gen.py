"""Restored float features must remain eligible for differential execution."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import clang_oracle_float_gen as gen
finally:
    sys.path.pop(0)


class FloatKnownShapeTests(unittest.TestCase):
    def test_constant_float_comparison_inside_negated_float_sum(self):
        comparison = gen.E("bin", a="<", k=[
            gen.E("const", a=0.0625, t=gen.F32),
            gen.E("const", a=602000.0, t=gen.F32)])
        expression = gen.E("bin", a="+", k=[comparison,
            gen.E("const", a=1.5, t=gen.F32)])
        self.assertTrue(gen.needs_fconst_fold(gen.E("un", a="-", k=[expression])))
        self.assertFalse(gen.is_fconst(comparison))
        cast = gen.E("cast", t=gen.F32, k=[comparison])
        self.assertFalse(gen.needs_fconst_fold(gen.E("un", a="-", k=[cast])))
        variable = gen.E("var", a=gen.Decl("f", gen.F32, "global"))
        comparison.k[1] = variable
        self.assertFalse(gen.needs_fconst_fold(gen.E("un", a="-", k=[expression])))
        self.assertFalse(gen.known_shapes(gen.generate(219, off=frozenset(gen.KNOWN_BUGS))))

    def test_only_disabled_shapes_block_oracle_execution(self):
        integer = gen.E("const", a=-72, t=gen.I32)
        expressions = {
            "fretconv": integer,
            "fu32cast": gen.E("cast", t=gen.F32, k=[
                gen.E("cast", t=gen.U32, k=[integer])]),
        }
        for feature, expression in expressions.items():
            program = gen.Program(0)
            function = gen.Func("probe", gen.F32, [], "helper")
            function.body.stmts.append(gen.S("ret", e=[expression]))
            program.funcs.append(function)
            for disabled in (frozenset({feature}), frozenset(),
                             frozenset({"fdivround"})):
                with self.subTest(feature=feature, disabled=disabled):
                    program.off = disabled
                    expected = {feature} if feature in disabled else set()
                    self.assertEqual(gen.known_shapes(program), expected)

    def test_local_float_array_loop_context_is_narrowly_steered(self):
        generator = gen.Gen(0, off=frozenset({"farrloopindex"}))
        fn = gen.Func("probe", gen.F32, [], "test")
        generator.prog.funcs.append(fn)
        array = gen.Decl("a", gen.F32, "local", dims=(4,))
        index = gen.Decl("i", gen.I16, "local")
        lv = gen.E("idx", [gen.E("var", a=index)], a=array)
        branch = gen.Block()
        branch.stmts.append(gen.S("expr", [gen.E("asg", [
            lv, gen.E("const", a=1.0, t=gen.F32)], a="=")]))
        nested = gen.Block()
        nested.stmts.append(gen.S("while", [gen.E("var", a=index)], [gen.Block()]))
        fn.body.stmts.extend([
            gen.S("while", [gen.E("var", a=index)], [nested]),
            gen.S("if", [gen.E("var", a=index)], [branch]),
            gen.S("while", [gen.E("var", a=index)], [gen.Block()]),
        ])
        self.assertEqual(gen.known_shapes(generator.prog), {"farrloopindex"})
        array.storage = "global"
        self.assertEqual(gen.known_shapes(generator.prog), set())
        array.storage = "local"
        later = fn.body.stmts.pop()
        self.assertEqual(gen.known_shapes(generator.prog), set())
        fn.body.stmts.append(later)
        generator.off = generator.prog.off = frozenset(gen.KNOWN_BUGS)
        generator.steer()
        self.assertEqual(gen.known_shapes(generator.prog), set())
        self.assertEqual(lv.k[0].op, "var")
        generator.off = generator.prog.off = frozenset({"farrloopindex"})
        generator.steer()
        self.assertEqual(gen.known_shapes(generator.prog), set())
        self.assertEqual(lv.k[0].op, "const")


ADDED = frozenset({"fswitch", "fdo", "fbrk", "fviaptr", "frec", "fmixcmp", "fpun", "shadow"})


def statements(block, loops=()):
    """(statement, kinds of the enclosing loops) through a block."""
    for statement in block.stmts:
        yield statement, loops
        inner = loops + (statement.op,) if statement.op in ("for", "while", "do") else loops
        for sub in statement.b:
            if sub is not None:
                yield from statements(sub, inner)


def expressions(program):
    """(expression, parent or None) through every function."""
    stack = [(gen.slot_get(slot), None) for slot in gen.expr_slots(program)]
    seen = set()
    for node, parent in stack:
        for kid in node.k:
            seen.add(id(kid))
    for node, parent in stack:
        if id(node) not in seen:
            yield from under(node)


def under(root):
    stack = [(root, None)]
    while stack:
        node, parent = stack.pop()
        yield node, parent
        stack.extend((kid, node) for kid in node.k)


def traits(program):
    found = set()
    if any(struct.union for struct in program.structs):
        found.add("fpun")
    for function in program.funcs:
        outer = gen.base.outer_names(program, function)
        if any(decl.name in outer for block in gen.base.nested_blocks(function)
               for decl in block.decls):
            found.add("shadow")
        if function.via_ptr:
            found.add("fviaptr")
        if function.kind == "rec":
            found.add("frec")
        for statement, _ in statements(function.body):
            found |= {"switch": {"fswitch"}, "do": {"fdo"},
                      "break": {"fbrk"}, "continue": {"fbrk"}}.get(statement.op, set())
    return found


def mixed_comparisons(program):
    """Comparisons of a float with an integer."""
    return sum(1 for node, _ in expressions(program)
               if node.op == "bin" and node.a in gen.CMP
               and sorted(gen.ty(k) is gen.F32 for k in node.k) == [False, True])


class AddedFloatConstructTests(unittest.TestCase):
    def test_each_added_construct_is_generated_and_follows_its_feature(self):
        with_all, without = set(), set()
        mixed = plain = 0
        for seed in range(1, 41):
            with_all |= traits(gen.generate(seed))
            without |= traits(gen.generate(seed, off=ADDED))
            mixed += mixed_comparisons(gen.generate(seed))
            plain += mixed_comparisons(gen.generate(seed, off=ADDED))
        self.assertEqual(with_all, set(ADDED) - {"fmixcmp"})
        self.assertEqual(without, set())
        # steering alone already leaves the odd mixed comparison
        self.assertGreater(mixed, 10 * max(plain, 1))

    def test_continue_never_skips_the_step_at_the_end_of_a_while_body(self):
        continues = 0
        for seed in range(1, 201):
            for function in gen.generate(seed).funcs:
                for statement, loops in statements(function.body):
                    if statement.op == "continue":
                        continues += 1
                        self.assertIn(loops[-1], ("for", "do"))
                    elif statement.op == "break":
                        self.assertTrue(loops)
        self.assertGreater(continues, 100)

    def test_punned_reads_never_see_the_sign_of_the_float(self):
        reads = 0
        for seed in range(1, 121):
            program = gen.generate(seed)
            for node, parent in expressions(program):
                if node.op != "fld" or not node.a.t.signed is False or node.k[0].op != "var" \
                        or not getattr(node.k[0].a.t, "union", False):
                    continue
                if parent is not None and parent.op == "asg" and parent.k[0] is node:
                    continue        # a whole-value store of finite bits
                reads += 1
                top = not node.a.dims or node.k[1].a == node.a.dims[0] - 1
                masked = parent is not None and parent.op == "bin" and parent.a == "&" \
                    and parent.k[1].op == "const" and parent.k[1].a == node.a.t.hi >> 1
                self.assertEqual(masked, top)
            # the checksum reads the union through its float alone
            source = gen.render(program)
            self.assertNotIn("mix((uint32_t)fu0", source)
            if any(struct.union for struct in program.structs):
                self.assertIn("mixf(fu0.f);", source)
        self.assertGreater(reads, 100)

    def test_fixed_shapes_are_detected_and_can_be_steered_explicitly(self):
        for feature in ("blockinitsfx", "shadowtype"):
            with self.subTest(feature=feature):
                self.assertIn(feature, gen.FEATURES)
                seen = False
                for seed in range(1, 121):
                    plain = gen.generate(seed)
                    plain.off = frozenset({feature})
                    seen |= bool(gen.known_shapes(plain))
                    self.assertFalse(gen.known_shapes(
                        gen.generate(seed, off=frozenset({feature}))))
                self.assertTrue(seen)

    def test_steered_hiding_keeps_the_type_of_the_hidden_declaration(self):
        kept = 0
        for seed in range(1, 121):
            program = gen.generate(seed, off=frozenset({"shadowtype"}))
            for function in program.funcs:
                outer = gen.base.outer_names(program, function)
                for block in gen.base.nested_blocks(function):
                    for decl in block.decls:
                        if decl.name in outer:
                            kept += 1
                            self.assertIs(outer[decl.name], decl.t)
        self.assertGreater(kept, 50)

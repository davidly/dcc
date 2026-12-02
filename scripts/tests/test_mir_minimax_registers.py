"""Public-ABI and callback-clobber checks for recursive byte search workers."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def probe_source():
    original = (ROOT / 'tests/ttt.c').read_text()
    start = original.index('ttt_t MinMax(')
    end = original.index('\nint FindSolution', start)
    prefix, body = original[:start], original[start:end]
    declarations = '\n'.join('extern ttt_t dirty%d(void);' % n for n in range(9))
    prefix = prefix.replace('pfunc_t winner_functions[9]', declarations + '\npfunc_t winner_functions[9]')
    # Keep the winner functions' ordinary C returns, then deliberately clobber
    # every caller-saved argument register in an assembly callback wrapper.
    table_start = prefix.index('pfunc_t winner_functions[9]')
    table_end = prefix.index('};', table_start)
    table = prefix[table_start:table_end]
    table = re.sub(r'pos(\d)func', r'dirty\1', table)
    prefix = prefix[:table_start] + table + prefix[table_end:]
    wrappers = ['extern ttt_t clobber_regs(ttt_t value);']
    for n in range(9):
        wrappers.append('ttt_t dirty%d(void) { return clobber_regs(pos%dfunc()); }' % (n, n))
    wrappers.append(r"""
#asm
	public _clobber_regs
_clobber_regs:
	pop hl
	pop de
	push de
	push hl
	ld l,e
	ld h,0
	push hl
	ld hl,(_callback_count)
	inc hl
	ld (_callback_count),hl
	pop hl
	ld bc,1234h
	ld de,5678h
	ret
#endasm
""")
    # Volatile counting deliberately excludes the reference from the strict
    # schedule, so it exercises the independent general MIR lowering path.
    optimized = body.replace('MinMax', 'search_node')
    reference = body.replace('MinMax', 'reference_node').replace('g_Moves', 'reference_moves')
    return (prefix + optimized + '\nvolatile uint32_t reference_moves;\n'
            + reference + '\nunsigned int callback_count;\n'
            + '\n'.join(wrappers) + r'''
unsigned char saved_board[9];
unsigned char original_board[9];
int exercise(unsigned char alpha, unsigned char beta, unsigned char depth,
             unsigned char move, uint32_t initial)
{
    unsigned char fast, slow;
    uint32_t fast_count;
    unsigned int fast_callbacks;
    unsigned int i;
    for (i=0;i<9;++i) original_board[i]=g_board[i];
    g_Moves=initial;
    callback_count=0;
    fast=search_node(alpha,beta,depth,move);
    fast_count=g_Moves;
    fast_callbacks=callback_count;
    for (i=0;i<9;++i) {
        saved_board[i]=g_board[i];
        if (g_board[i]!=original_board[i]) return 1;
    }
    reference_moves=initial;
    callback_count=0;
    slow=reference_node(alpha,beta,depth,move);
    if (fast!=slow || fast_count!=reference_moves || fast_callbacks!=callback_count) return 2;
    for (i=0;i<9;++i)
        if (saved_board[i]!=g_board[i]) return 3;
    return 0;
}
int main(void)
{
    unsigned int seed, i;
    unsigned char depth, alpha, beta, move;
    for (seed=0;seed<3;++seed) {
        for (i=0;i<9;++i) g_board[i]=0;
        move=seed==2 ? 4 : seed;
        g_board[move]=1;
        if (exercise(2,9,0,move,0xffffff00UL)) return 10;
    }
    for (seed=0;seed<128;++seed) {
        for (i=0;i<9;++i) g_board[i]=1+((seed+i*3)%2);
        /* Three empty cells bound the differential search, even at depth 255. */
        g_board[seed%9]=0;
        g_board[(seed+3)%9]=0;
        g_board[(seed+5)%9]=0;
        depth=(unsigned char)(seed%10);
        if (seed%7==0) depth=255;
        alpha=(unsigned char)(seed*17);
        beta=(unsigned char)(255-seed*13);
        if (seed%3==0) { alpha=2; beta=9; }
        move=(unsigned char)(seed%9);
        if (exercise(alpha,beta,depth,move,0xfffffff0UL)) return 11;
    }
    printf("minimax register workers passed\n");
    return 0;
}
''')


@unittest.skipUnless((ROOT / 'dcc').is_file() and shutil.which('ntvcm'), 'built DCC and ntvcm required')
class MinimaxRegisterTests(unittest.TestCase):
    def test_register_workers_match_general_lowering_with_hostile_callbacks(self):
        with tempfile.TemporaryDirectory(prefix='dcc-minimax-registers-') as temporary:
            base = Path(temporary)
            source = base / 'probe.c'
            source.write_text(probe_source())
            for stack in (False, True):
                for peep in (False, True):
                    with self.subTest(stack=stack, peep=peep):
                        build = base / ('%s-%s' % (stack, peep))
                        cmd = [str(ROOT/'dccmake'), '--no-config', 'dcc-input='+str(source),
                               'dcc-output=probe', 'dcc-build-dir='+str(build),
                               'dcc-peep='+str(peep).lower(), 'dcc-stack-check='+str(stack).lower(),
                               'dcc-runtime='+str(ROOT/'DCCRTL.MAC')]
                        env = dict(os.environ, DCC_FORCE_STACK_CHECK='0', DCC_MIR_MACHINE_REPORT='1')
                        result = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, timeout=60)
                        self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
                        assembly = (build/'PROBE.MAC').read_text()
                        self.assertEqual(assembly.count('MIR minimax-register-workers'), 1, result.stderr)
                        result = subprocess.run([shutil.which('ntvcm'), '-s:0', 'PROBE.COM'],
                                                cwd=build, capture_output=True, text=True, timeout=30)
                        self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
                        self.assertEqual(result.stdout.strip(), 'minimax register workers passed')


if __name__ == '__main__': unittest.main()

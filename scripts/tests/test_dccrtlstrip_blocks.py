import os
import shutil
import subprocess
import unittest
from pathlib import Path
from scripts.tests.version_header import compile_host_tool


REPO_ROOT = Path(__file__).resolve().parents[2]
SOURCE = REPO_ROOT / "src/dccrtlstrip/dccrtlstrip.c"
APP_STRIP_SOURCE = REPO_ROOT / "src/dccrtlstrip/dcc_app_strip.c"
RUNTIME = REPO_ROOT / "DCCRTL.MAC"


class DccRtlStripBlockTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.workspace = REPO_ROOT / "build" / (
            "test-strip-blocks-%d" % os.getpid()
        )
        cls.workspace.mkdir(parents=True, exist_ok=True)
        cls.tool = cls.workspace / ("dccrtlstrip.exe" if os.name == "nt" else "dccrtlstrip")
        compile_host_tool([SOURCE, APP_STRIP_SOURCE], cls.tool, cls.workspace, flags=("-O2",))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.workspace, ignore_errors=True)

    def strip_roots(self, *symbols):
        app = self.workspace / "APP.MAC"
        output = self.workspace / "RTLMIN.MAC"
        lines = []
        for symbol in symbols:
            lines.append("        extrn   %s\n" % symbol)
            lines.append("        call    %s\n" % symbol)
        lines.append("        end\n")
        app.write_text("".join(lines))
        subprocess.run(
            [
                str(self.tool),
                "-r",
                str(RUNTIME),
                "-o",
                str(output),
                str(app),
            ],
            cwd=REPO_ROOT,
            check=True,
        )
        return output.read_text()

    def strip_root(self, symbol):
        return self.strip_roots(symbol)

    def test_getchar_keeps_pushback_without_file_input(self):
        rtl = self.strip_root("__gchr")
        self.assertIn("__ugvalid:", rtl)
        self.assertIn("__ugchars:", rtl)
        self.assertIn("__ugget:", rtl)
        self.assertNotIn("__fgetc:", rtl)
        self.assertNotIn("___getc_ch:", rtl)
        self.assertNotIn("_read:", rtl)

    def test_memory_snapshot_does_not_keep_allocator(self):
        rtl = self.strip_root("_meminfo")
        self.assertIn("_meminfo:", rtl)
        self.assertNotIn("_malloc:", rtl)
        self.assertNotIn("_free:", rtl)
        self.assertNotIn("__mlh:", rtl)
        self.assertNotIn("__frcoal:", rtl)

        for roots in ((), ("_malloc",), ("_free",), ("_malloc", "_free")):
            with self.subTest(roots=roots):
                rtl = self.strip_roots(*roots)
                self.assertNotIn("_meminfo", rtl.lower())

    def test_fgetc_keeps_private_byte_and_shared_pushback(self):
        rtl = self.strip_root("__fgetc")
        self.assertIn("___getc_ch:", rtl)
        self.assertIn("__ugvalid:", rtl)
        self.assertIn("__ugchars:", rtl)
        self.assertIn("__ugget:", rtl)
        self.assertIn("_read:", rtl)

    def test_fgets_keeps_shared_cache_loader_without_read_wrapper(self):
        rtl = self.strip_root("_fgets")
        for label in ("__rdload:", "__rdsto:", "__rdck:", "__dma:",
                      "__ugget:", "__gchr:"):
            self.assertIn(label, rtl)
        self.assertNotIn("_read:", rtl)

        rtl = self.strip_root("_read")
        self.assertIn("__rdload:", rtl)
        self.assertIn("__rdsto:", rtl)
        self.assertNotIn("_fgets:", rtl)
        self.assertNotIn("__fgets_start:", rtl)

    def test_multibyte_state_stays_in_owning_blocks(self):
        rtl = self.strip_root("_mblen")
        self.assertNotIn("__mbs_n:", rtl)
        self.assertNotIn("__wcs_n:", rtl)
        self.assertNotIn("_exec:", rtl)

        rtl = self.strip_root("_mbstowcs")
        self.assertIn("__mbs_n:", rtl)
        self.assertNotIn("__wcs_n:", rtl)
        self.assertNotIn("_wcstombs:", rtl)

        rtl = self.strip_root("_wcstombs")
        self.assertNotIn("__wcs_n:", rtl)
        self.assertNotIn("__mbs_n:", rtl)
        self.assertNotIn("_mbstowcs:", rtl)

    def test_strtod_range_state_keeps_only_required_conversion_blocks(self):
        rtl = self.strip_root("_atof")
        self.assertIn("__atf_range:", rtl)
        self.assertNotIn("_strtod:", rtl)
        self.assertNotIn("_errno:", rtl)

        rtl = self.strip_root("_strtod")
        self.assertIn("_atof:", rtl)
        self.assertIn("__atf_range:", rtl)
        self.assertIn("_errno:", rtl)

        for symbol in ("_atoi", "_atol"):
            rtl = self.strip_root(symbol)
            self.assertNotIn("__atf_range:", rtl)
            self.assertNotIn("_errno:", rtl)

    def test_exec_does_not_keep_multibyte_counters(self):
        rtl = self.strip_root("_exec")
        self.assertIn("_exec:", rtl)
        self.assertNotIn("__mbs_n:", rtl)
        self.assertNotIn("__wcs_n:", rtl)

    def test_exec_stage_scratch_stays_in_common_exec_block(self):
        for symbol in ("_exec", "_execv"):
            rtl = self.strip_root(symbol)
            self.assertIn("__xctbf:", rtl)
            self.assertIn("__xctln:", rtl)
            self.assertIn("__xtemp:", rtl)

        for symbol in ("__xfit", "__xacom", "__xwcp", "_mblen"):
            rtl = self.strip_root(symbol)
            self.assertNotIn("__xctbf:", rtl)
            self.assertNotIn("__xctln:", rtl)
            self.assertNotIn("__xtemp:", rtl)

    def test_tmpnam_does_not_keep_tmpfile_constants(self):
        rtl = self.strip_root("_tmpnam")
        self.assertIn("_tmpnam:", rtl)
        self.assertNotIn("NTMP     equ    4", rtl)
        self.assertNotIn("TN_NSZ   equ    16", rtl)
        self.assertNotIn("_tmpfile:", rtl)

    def test_tmpfile_keeps_its_constants_without_fclose(self):
        rtl = self.strip_root("_tmpfile")
        self.assertIn("NTMP     equ    4", rtl)
        self.assertIn("TN_NSZ   equ    16", rtl)
        # _fclose is a second label on _close's body (which tmpfile keeps
        # anyway); what must not come along is any stdio fclose code.
        self.assertNotIn("jp      _close", rtl)
        self.assertNotIn("_fclose(fp)", rtl)

    def test_sinh_and_cosh_do_not_keep_tanh(self):
        for symbol in ("_sinhf", "_coshf"):
            rtl = self.strip_root(symbol)
            self.assertIn("__hypd:", rtl)
            self.assertIn("__hyp_xlo:", rtl)
            self.assertNotIn("_tanhf:", rtl)

    def test_gmtime_and_localtime_keep_only_calendar_core(self):
        for symbol in ("_gmtime", "__ltim"):
            rtl = self.strip_root(symbol)
            self.assertIn("_gmtime:", rtl)
            self.assertIn("__cal_core:", rtl)
            self.assertIn("CDZ0004:", rtl)
            self.assertNotIn("mkt_swap_tm:", rtl)
            self.assertNotIn("_mktime:", rtl)
            self.assertNotIn("_difftime:", rtl)
            self.assertNotIn("__asc_data:", rtl)

    def test_asctime_keeps_only_formatting_data(self):
        rtl = self.strip_root("_asctime")
        self.assertIn("__asc_data:", rtl)
        self.assertIn("CDS0:", rtl)
        self.assertIn("CDS1:", rtl)
        self.assertNotIn("__cal_core:", rtl)
        self.assertNotIn("_mktime:", rtl)
        self.assertNotIn("_difftime:", rtl)
        self.assertNotIn("_sprintf:", rtl)

    def test_time_keeps_checked_conversion_core(self):
        rtl = self.strip_root("_time")
        self.assertIn("_time:", rtl)
        self.assertIn("__tmcv:", rtl)
        self.assertNotIn("_difftime:", rtl)
        self.assertNotIn("_mktime:", rtl)

    def test_mktime_keeps_core_without_other_public_time_functions(self):
        rtl = self.strip_root("_mktime")
        self.assertIn("__cal_core:", rtl)
        self.assertIn("mkt_swap_tm:", rtl)
        self.assertNotIn("_difftime:", rtl)
        self.assertNotIn("__asc_data:", rtl)

    def test_strftime_is_self_contained(self):
        rtl = self.strip_root("_strftime")
        self.assertIn("_strftime:", rtl)
        self.assertIn("SFTNAMES:", rtl)
        for marker in (
            "_mktime:",
            "_gmtime:",
            "__cal_core:",
            "_asctime:",
            "__asc_data:",
            "_sprintf:",
        ):
            self.assertNotIn(marker, rtl)

    def test_accepted_fastcall_entries_exclude_general_prologues(self):
        pairs = (
            ("__mlh", "_malloc"),
            ("__frcoal", "_free"),
            ("__ncf", "__ncmp"),
            ("__smf", "__scmp"),
            ("__scf", "__scpy"),
            ("__icf", "__sicm"),
            ("__mhf", "__mchr"),
            ("__cmpf", "__mcmp"),
            ("__mcf", "__mcpy"),
        )
        for fast, general in pairs:
            rtl = self.strip_root(fast)
            self.assertIn(fast + ":", rtl)
            self.assertNotIn(general + ":", rtl)

            rtl = self.strip_root(general)
            self.assertIn(general + ":", rtl)
            self.assertIn(fast + ":", rtl)

    def test_rejected_fastcall_reorders_remain_unchanged(self):
        pairs = (
            ("__chf", "__schr"),
            ("__rcf", "__srch"),
            ("__ssf", "__sstr"),
            ("__msf", "__mset"),
        )
        for fast, general in pairs:
            rtl = self.strip_root(fast)
            self.assertIn(fast + ":", rtl)
            self.assertIn(general + ":", rtl)

    def test_biosreg_is_independent_of_convenience_wrappers(self):
        rtl = self.strip_roots("__biosf", "__bhf")
        self.assertIn("__bios_dispatch:", rtl)
        self.assertNotIn("_biosreg:", rtl)
        self.assertNotIn("__biosreg_dispatch:", rtl)

        rtl = self.strip_root("_biosreg")
        self.assertIn("_biosreg:", rtl)
        self.assertIn("__biosreg_dispatch:", rtl)
        self.assertNotIn("__bios_dispatch:", rtl)
        self.assertNotIn("__biosf:", rtl)
        self.assertNotIn("__bhf:", rtl)

    def test_fused_divmod_excludes_cache_but_cached_entries_keep_it(self):
        rtl = self.strip_root("__udivmod")
        self.assertIn("__udivmod:", rtl)
        self.assertNotIn("__dmcx:", rtl)
        self.assertNotIn("__dmval:", rtl)

        for symbol in ("__divu", "__modu"):
            rtl = self.strip_root(symbol)
            self.assertIn("__dmcx:", rtl)
            self.assertIn("__dmval:", rtl)

    def test_q2u_is_direct_alias_and_qsort_isolated(self):
        rtl = self.strip_root("__q2u")
        self.assertIn("__q2u:\nD16U:", rtl)
        self.assertNotIn("call    D16U             ; fixed divider quotient", rtl)

        rtl = self.strip_root("_qsort")
        self.assertIn("_qsort:", rtl)
        self.assertNotIn("_bsearch:", rtl)
        self.assertNotIn("_abs:", rtl)

    def test_combined_roots_keep_only_required_shared_classes(self):
        rtl = self.strip_roots(
            "__gchr",
            "_mbstowcs",
            "_exec",
            "_tmpnam",
            "_sinhf",
            "_gmtime",
            "__scf",
            "__udivmod",
            "_qsort",
        )
        for marker in (
            "__ugget:",
            "__mbs_n:",
            "_exec:",
            "_tmpnam:",
            "__hypd:",
            "__cal_core:",
            "__modu:",
            "__dmcx:",
            "__dmval:",
            "__scf:",
            "__udivmod:",
            "_qsort:",
        ):
            self.assertIn(marker, rtl)
        for marker in (
            "__fgetc:",
            "___getc_ch:",
            "__wcs_n:",
            "_tmpfile:",
            "_tanhf:",
            "_difftime:",
            "_mktime:",
            "__scpy:",
            "_bsearch:",
        ):
            self.assertNotIn(marker, rtl)


if __name__ == "__main__":
    unittest.main()

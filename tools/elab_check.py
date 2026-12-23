# NEXTGX4000 (from NEXT7800): syntax and elaboration check of the Verilog / SystemVerilog
# sources with slang (pip install pyslang), before a build is handed over.
#   python3 tools/elab_check.py <top> <file list> [-DNAME ...]
#   (top "all": every module in the files, used or not, as Vivado reads them
#   all: 0.2's lesson, a module nothing uses failed Vivado's parse)
# Exits 1 on an error.  The Xilinx primitives (BUFG, ODDR, MMCME2_BASE ...)
# come as empty black boxes from tools/xilinx_stubs.v (in the file list).
# Width and unused-signal warnings, which Vivado gives too, are left out.
import sys, pyslang

top, flist = sys.argv[1], sys.argv[2]
extra = [a for a in sys.argv[3:]]
files = [l.strip() for l in open(flist) if l.strip() and not l.startswith('#')]

d = pyslang.driver.Driver()
d.addStandardArgs()
args = ['slang'] + ([] if top == 'all' else ['--top', top]) + [ '--timescale', '1ns/1ps', '-Wnone', '-Werror=unknown-module',
        '--ignore-unknown-modules=false', '--error-limit', '60', '--compat', 'all', '--allow-use-before-declare', '--single-unit'] + extra + files
if not d.parseCommandLine(' '.join('"%s"' % a for a in args), pyslang.driver.CommandLineOptions()):
    sys.exit(2)
if not d.processOptions():
    sys.exit(2)
ok1 = d.parseAllSources()
comp = d.createCompilation()
ok2 = d.reportCompilation(comp, False)
errs = sum(1 for x in comp.getAllDiagnostics() if x.isError())
ok = errs == 0
print('errors:', errs)
print('elaboration:', 'OK' if ok else 'ERRORS')
sys.exit(0 if ok else 1)

#!/usr/bin/env python3
"""rgsplit2.py: rgsplit.py with the evidence-keeping rg-run2.sh. Same arguments as rgsplit.py."""
import importlib.util
import os
import sys

BIN = '/home/dave/dcc-plan/bin'
spec = importlib.util.spec_from_file_location('rgsplit', os.path.join(BIN, 'rgsplit.py'))
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
mod.RG_RUN = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'rg-run2.sh')
sys.exit(mod.main())

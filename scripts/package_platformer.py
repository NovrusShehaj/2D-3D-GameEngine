#!/usr/bin/env python3
"""Compatibility wrapper (P13 name): package_sample.py --sample platformer."""
import pathlib
import subprocess
import sys

script = pathlib.Path(__file__).resolve().with_name("package_sample.py")
sys.exit(subprocess.call([sys.executable, str(script), "--sample", "platformer", *sys.argv[1:]]))

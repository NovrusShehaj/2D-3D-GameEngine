#!/usr/bin/env python3
"""Run bounded commands and retain exact arguments, outputs, and exit codes."""
import json, os, pathlib, subprocess, sys, time
root=pathlib.Path(__file__).resolve().parents[1]
out=root/'.cursor/evidence';out.mkdir(parents=True,exist_ok=True)
ledger=out/'commands.json'
records=json.loads(ledger.read_text()) if ledger.exists() else []
name=sys.argv[1];args=sys.argv[2:];start=time.monotonic()
try:
 p=subprocess.run(args,cwd=root,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=600)
 code=p.returncode;output=p.stdout
except (OSError,subprocess.TimeoutExpired) as e:
 code=None;output=str(e)
(out/(name+'.log')).write_text(output)
records.append(dict(name=name,args=args,cwd=str(root),exit=code,seconds=time.monotonic()-start,log=name+'.log'))
ledger.write_text(json.dumps(records,indent=2)+'\n')
print(name,'exit=',code,output[-1800:])
sys.exit(code if code is not None and code>=0 else 1)

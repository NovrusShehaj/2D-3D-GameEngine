from pathlib import Path
import os,subprocess,sys,time,json
root=Path('/home/nov/Github/2D-3D-GameEngine');stage=Path('/tmp/roadmap-audit-20261118')
env=dict(os.environ,PATH='/home/nov/.local/share/mise/installs/cmake/4.5.0/cmake-4.5.0-linux-x86_64/bin:'+os.environ['PATH'],MAKEFLAGS='--jobserver-style=pipe',XDG_SESSION_TYPE='x11',LIBGL_ALWAYS_SOFTWARE='1',LP_NUM_THREADS='0',TSAN_OPTIONS='halt_on_error=1',ASAN_OPTIONS='detect_leaks=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
mode=sys.argv[1];select=sys.argv[2] if len(sys.argv)>2 else ''
steps=[('build',['cmake','--build','build/'+mode,'--parallel','2'])]
if select: steps=[('build',['cmake','--build','build/'+mode,'--target','OpenWorldSandboxTests','StreamingPolicyTests','VehicleTests','NavigationTests','AITests','IKTests','EnvironmentalAudioTests','AdvancedRenderUnitTests','--parallel','2'])]
args=['ctest','--test-dir','build/'+mode,'--output-on-failure','--no-tests=error']
if select: args+=['-R',select]
steps.append(('ctest',args));results=[]
for label,args in steps:
 print(mode,label,'start',flush=True);start=time.monotonic()
 with (stage/(mode+'-'+label+'.log')).open('w') as f: r=subprocess.run(args,cwd=root,env=env,stdout=f,stderr=subprocess.STDOUT)
 results.append({'step':label,'command':args,'exit_code':r.returncode,'seconds':time.monotonic()-start});(stage/(mode+'-commands.json')).write_text(json.dumps(results,indent=2)+'\n')
 print(mode,label,'exit',r.returncode,flush=True)
 if r.returncode: sys.exit(r.returncode)

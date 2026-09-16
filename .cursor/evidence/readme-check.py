import os,pathlib,subprocess,json,time,tarfile
root=pathlib.Path.cwd();destination=root/'build/astra-readme'
destination.mkdir(exist_ok=True)
with tarfile.open(root/'build/GameEngine-0.1.0-source.tar.gz') as archive:archive.extractall(destination,filter='data')
cwd=destination/'GameEngine-0.1.0'
env=os.environ.copy();env['PATH']=str(root/'.tools/cmake-4.0.3-linux-x86_64/bin')+':'+env['PATH'];env['CMAKE_PREFIX_PATH']=str(root/'.tools/install')
records=[]
commands=[['cmake','--preset','debug'],['cmake','--build','--preset','debug','--parallel','2'],['ctest','--test-dir','build/debug','--output-on-failure','--no-tests=error'],['./build/debug/Sandbox','--frames','120','--metrics'],['cmake','--preset','release'],['cmake','--build','--preset','release','--parallel','2'],['ctest','--test-dir','build/release','--output-on-failure','--no-tests=error'],['cmake','--preset','sanitize'],['cmake','--build','--preset','sanitize','--parallel','2'],['ctest','--test-dir','build/sanitize','--output-on-failure','--no-tests=error']]
for i,args in enumerate(commands):
 start=time.monotonic();p=subprocess.run(args,cwd=cwd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
 log=f'readme-{i}.log';(root/'.cursor/evidence'/log).write_text(p.stdout)
 records.append(dict(args=args,cwd=str(cwd),exit=p.returncode,log=log,seconds=time.monotonic()-start))
 print(args,'exit',p.returncode)
(root/'.cursor/evidence/readme-commands.json').write_text(json.dumps(records,indent=2))

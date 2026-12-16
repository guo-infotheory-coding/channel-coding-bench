import {realpathSync, existsSync, readFileSync, readdirSync, mkdtempSync, copyFileSync, writeFileSync, rmSync, statSync, chmodSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join,resolve,relative,isAbsolute,sep} from 'node:path';
import {randomInt} from 'node:crypto';

// Pages only publishes the viewer and an encrypted class file. No student code runs here.
if (process.env.GITHUB_ACTIONS) {
  const safe = new Set(['index.html','course.json','results.json']);
  for (const file of readdirSync('web',{withFileTypes:true})) {
    if(!file.isFile() || !safe.has(file.name)) throw Error('Unexpected file in web/');
  }
  const packet = JSON.parse(readFileSync('web/course.json','utf8'));
  if(Object.keys(packet).sort().join(',')!=='data,iv,pub,salt,v'||packet.v!==1||
     ![packet.pub,packet.data,packet.salt,packet.iv].every(v=>typeof v==='string'&&/^[A-Za-z0-9+/=-]+$/.test(v))||
     packet.iv.length!==16||packet.salt.length!==24||packet.data.length<60)
    throw Error('Use only the encrypted course.json exported by the TA tool');
  writeFileSync('web/results.json','{}');
  console.log('TA-published leaderboard only. No submissions executed.');
  process.exit(0);
}
const flag=process.argv.indexOf('--class');
if(flag<0 || !process.argv[flag+1] || process.argv[flag+1].startsWith('--'))
  throw Error('Usage: node judge.mjs --class <private folder outside this repository>');
const classDir=realpathSync(process.argv[flag+1]);
const rel=relative(realpathSync('.'),classDir);
if(!isAbsolute(rel) && !rel.startsWith('..'+sep))throw Error('Keep class files outside this repository.');
const topics = ['rm','ebch','rs_erasure','rs_error'];
const seed = Number(process.env.BENCH_SEED || randomInt(1, 2 ** 32));
if(!Number.isInteger(seed)||seed<1||seed>=2**32) throw Error('Invalid BENCH_SEED');
const image = 'gcc:14';
const native = process.argv.includes('--native');


const rows = [];
function run(command,args,cwd,timeout=60000) {
  return spawnSync(command,args,{cwd,timeout,encoding:'utf8',maxBuffer:65536,windowsHide:true});
}
function test(dir,topic,ext) {
  const num = topics.indexOf(topic)+1;
  const cpp = ext==='cpp';
  const src = 'solution.'+ext;
  const steps = [
    ['gcc','-std=c11','-O2','-DTOPIC='+num,'-c','bench.c','-o','bench.o'],
    [cpp?'g++':'gcc',cpp?'-std=c++17':'-std=c11','-O2',src,'bench.o','-lm','-o','test.exe'],
    ['./test.exe',String(seed)]
  ];
  let res;
  if (native) {
    for (const [cmd,...args] of steps) {
      res=run(cmd==='./test.exe'?resolve(dir,'test.exe'):cmd,args,dir);
      if(res.status!==0) break;
    }
  } else {
    // Only fixed command names, topic numbers, language choices and a numeric seed enter the shell.
    const script='cp /input/* . && '+steps.map(s=>s.join(' ')).join(' && ');
    res=run('docker',['run','--rm','--network=none','--cpus=1','--pids-limit=64',
      '--memory=768m','--cap-drop=ALL','--security-opt=no-new-privileges',
      '--read-only','--tmpfs','/tmp:rw,exec,nosuid,size=256m,mode=1777',
      '--user','65534:65534','-v',dir+':/input:ro','-w','/tmp',
      image,'timeout','-k','2','45','sh','-c',script],dir);
    if ([125,126,127].includes(res.status)) throw Error('Docker runner failed');
  }
  if(res.error?.code==='ENOENT') throw res.error;
  if(res.status!==0) return {status:res.status===124?'超时':'未通过'};
  try {
    const {encode,decode,cases:n,N,K,T,errors,perSnr,snrDb}=JSON.parse(res.stdout);
    if(![encode,decode].every(x=>Number.isFinite(x)&&x>0&&x<1e10))return {status:'计时异常'};
    if(num>=3 && n===32 && N===1024 && T===128)return {status:'通过',encode,decode};
    if(num<=2 && n===3072 && N===128 && K===64 && perSnr===1024 &&
       JSON.stringify(snrDb)==='[3,4,5]' && Array.isArray(errors) && errors.length===3 &&
       errors.every(x=>Number.isInteger(x)&&x>=0&&x<=perSnr)){
      const fer=errors.reduce((a,b)=>a+b,0)/n;
      return {status:fer===1?'全部帧错误':'通过',encode,decode,snrDb,perSnr,errors,fer};
    }
  } catch {}
  return {status:'输出异常'};
}

const seen=new Set();
for (const topic of topics) {
  const folder=join(classDir,topic);
  if(!existsSync(folder)) continue;
  const files=readdirSync(folder,{withFileTypes:true});

  for (const file of files) {
    if(!/\.(c|cpp)$/i.test(file.name)) continue;
    const m=/^([A-Za-z0-9_-]{1,40})\.(c|cpp)$/.exec(file.name);
    if(!file.isFile()||!m) throw Error('Check submission path in '+topic);
    const [,id,ext]=m;
    if(seen.has(id.toLowerCase())) throw Error('Duplicate student ID near '+topic);
    seen.add(id.toLowerCase());
    const parent=mkdtempSync(join(tmpdir(),'ccbench-'));
    const dir=mkdtempSync(join(parent,'input-'));
    try {
      const input=join(folder,file.name);
      if(statSync(input).size>262144) throw Error('Submission exceeds 256 KiB');
      for(const name of ['codec.h','reference.h','bench.c']) copyFileSync(name,join(dir,name));
      copyFileSync(input,join(dir,'solution.'+ext));
      // The unprivileged container must be able to read only the staged files.
      if (!native) {
        for (const name of readdirSync(dir)) chmodSync(join(dir,name),0o644);
        chmodSync(dir,0o755);
      }
      const result=test(dir,topic,ext);
      rows.push({topic,id,lang:ext==='cpp'?'C++':'C',...result});
      console.log(topic,id,result.status);
    } finally {rmSync(parent,{recursive:true,force:true});}
  }
}

if(!rows.length) throw Error('No .c/.cpp files in the four topic folders. No new report written.');
const report={updated:new Date().toISOString(),seed,rows};
const result=join(classDir,'results.json');
writeFileSync(result,JSON.stringify(report,null,2)+'\n',{mode:0o600});
console.log('Private report saved to',result);

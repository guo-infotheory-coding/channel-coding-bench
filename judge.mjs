import {readFileSync, readdirSync, mkdtempSync, copyFileSync, writeFileSync, rmSync, statSync, chmodSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {randomInt, randomBytes, webcrypto} from 'node:crypto';

const topics = ['rm','ebch','rs_erasure','rs_error'];
const seed = Number(process.env.BENCH_SEED || randomInt(1, 2 ** 32));
if(!Number.isInteger(seed)||seed<1||seed>=2**32) throw Error('Invalid BENCH_SEED');
const image = 'gcc:14';
const native = process.argv.includes('--native');
if(native && process.env.GITHUB_ACTIONS) throw Error('Native mode is for local trusted code only');
const repo = process.env.GITHUB_REPOSITORY || '';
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
      res=run(cmd,args,dir);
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
    const {encode,decode,cases:n}=JSON.parse(res.stdout);
    if(n===32 && [encode,decode].every(x=>Number.isFinite(x)&&x>0&&x<1e10))
      return {status:'通过',encode,decode};
  } catch {}
  return {status:'输出异常'};
}

for (const topic of topics) {
  const folder=join('submissions',topic);
  const files=readdirSync(folder,{withFileTypes:true});
  const seen=new Set();
  for (const file of files) {
    if(file.name==='.gitkeep') continue;
    const m=/^([A-Za-z][A-Za-z0-9_-]{1,23})\.(c|cpp)$/.exec(file.name);
    if(!file.isFile()||!m) throw Error('Check submission path in '+topic);
    const [,id,ext]=m;
    if(seen.has(id.toLowerCase())) throw Error('Duplicate ID in '+topic);
    seen.add(id.toLowerCase());
    const dir=mkdtempSync(join(tmpdir(),'ccbench-'));
    try {
      const input=join(folder,file.name);
      if(statSync(input).size>262144) throw Error('Submission exceeds 256 KiB');
      for(const name of ['codec.h','reference.h','bench.c']) copyFileSync(name,join(dir,name));
      copyFileSync(input,join(dir,'solution.'+ext));
      // The unprivileged container must be able to read these public source files.
      if (!native) {
        for (const name of readdirSync(dir)) chmodSync(join(dir,name),0o644);
        chmodSync(dir,0o755);
      }
      const result=test(dir,topic,ext);
      rows.push({topic,id,lang:ext==='cpp'?'C++':'C',...result});
      if(!process.env.GITHUB_ACTIONS) console.log(topic,id,result.status);
    } finally {rmSync(dir,{recursive:true,force:true});}
  }
}
async function sealRun(run,course) {
  if(course.v!==1 || !course.data)throw Error('Missing encrypted course');
  const algorithm={name:'RSA-OAEP',hash:'SHA-256'};
  const pub=await webcrypto.subtle.importKey('spki',Buffer.from(course.pub,'base64'),algorithm,false,['encrypt']);
  const raw=randomBytes(32),iv=randomBytes(12);
  const key=await webcrypto.subtle.importKey('raw',raw,'AES-GCM',false,['encrypt']);
  const data=await webcrypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:Buffer.from('channel-coding/v1/run')},key,Buffer.from(JSON.stringify(run)));
  const wrapped=await webcrypto.subtle.encrypt({name:'RSA-OAEP'},pub,raw);
  const pack=bytes=>Buffer.from(bytes).toString('base64');
  return {v:1,iv:pack(iv),data:pack(data),wrapped:pack(wrapped)};
}

const report={updated:new Date().toISOString(),seed,repo,rows};
if(process.env.GITHUB_ACTIONS){
  const course=JSON.parse(readFileSync('web/course.json','utf8'));
  const packet=await sealRun(report,course);
  writeFileSync('web/results.json',JSON.stringify(packet)+'\n');
  console.log('Encrypted benchmark ready.');
}else{
  // Keep local plaintext outside the directory published to Pages.
  writeFileSync('results.json',JSON.stringify(report,null,2)+'\n',{mode:0o600});
  console.log('Local report: results.json (keep private)');
}

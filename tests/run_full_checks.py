"""Build integration checks. Optional: --presets path/to/your/Vital/library."""
from pathlib import Path
import argparse,subprocess,shutil,sys,os,json,zipfile
parser=argparse.ArgumentParser();parser.add_argument('--presets',default='');args=parser.parse_args()
project=Path(__file__).resolve().parents[1];sdk=Path(__import__('os').environ.get('MPC_SDK',str(project.parents[1])));src=project/'src'
out=project/'build/full-checks';out.mkdir(parents=True,exist_ok=True)
compiler=shutil.which('clang++') or shutil.which('g++')
if not compiler:raise SystemExit('A C++17 clang++ or g++ compiler is required.')
exe=out/('full_checks.exe' if sys.platform=='win32' else 'full_checks')
with (out/'build.log').open('w') as log:
    result=subprocess.run([compiler,'-std=c++17','-O2','-I'+str(sdk/'framework'),str(project/'tests/full_checks.cpp'),*[str(src/f) for f in ['Engine.cpp','Pffft.cpp','PffftCommon.cpp','WavetableImport.cpp','BankInflate.cpp']],'-o',str(exe)],stdout=log,stderr=subprocess.STDOUT)
if result.returncode:print((out/'build.log').read_text());raise SystemExit(result.returncode)
fixture=out/'test-content';presets=fixture/'Content/Presets';banks=fixture/'Content/Banks';presets.mkdir(parents=True,exist_ok=True);banks.mkdir(parents=True,exist_ok=True)
def preset(cutoff,style=None,comments=None,**extra):
    data={}
    if comments is not None:data['comments']=comments
    if style is not None:data['preset_style']=style
    data['synth_version']='1.0.6';data['settings']={'filter_1_cutoff':cutoff,'volume':3136,**extra}
    return json.dumps(data)
(presets/'01 Import Test.vital').write_text(preset(60))
for n in range(4,11):(presets/f'{n:02} Browser Fixture.vital').write_text(preset(40+n))
# 0.0.36: one sound per Vital style, with the names the Force actually carries (a
# space after "BA Acid Reso"'s prefix, an underscore on "PAD_Category Pad"). The file
# names keep their old prefixes so the checks prove the tag decides, not the name; the
# other fixtures carry no style, which is the All-only category. Keys has no sound, so
# it is the empty category the checks report on. The heart checks navigate by name, so
# the folder's size is free to grow.
# The comment holds an escaped `"preset_style":"Lead"` on purpose: the reader must
# skip it and take the real tag after it.
(presets/'BA Acid Reso.vital').write_text(preset(66,style='Bass',comments='MW: use \"preset_style\":\"Lead\" here'));(presets/'LD Puffball.vital').write_text(preset(68,style='Lead'));(presets/'PAD_Category Pad.vital').write_text(preset(67,style='Pad'))
(presets/'03 Unsupported.vital').write_text(preset(99,filter_1_model=99))
with zipfile.ZipFile(banks/'Imported Bank.vitalbank','w',compression=zipfile.ZIP_DEFLATED) as z:z.writestr('Presets/02 Bank Test.vital',preset(77))
with zipfile.ZipFile(banks/'Second Bank.vitalbank','w',compression=zipfile.ZIP_DEFLATED) as z:z.writestr('Presets/02 Bank Test.vital',preset(88,style='Sequence'))
external=fixture/'Content/Storage Tests';external.mkdir(exist_ok=True)
for name,values in [('A small',[31]),('B large',[71,72,73]),('C same size',[81]),('D empty',[])]:
    with zipfile.ZipFile(external/(name+'.vitalbank'),'w',compression=zipfile.ZIP_DEFLATED) as z:
        for i,value in enumerate(values):z.writestr('Presets/'+('Same name' if i==0 else 'Sound '+str(i))+'.vital',preset(value))
(external/'E broken.vitalbank').write_bytes(b'broken bank')
loose=external/'Loose Sounds';loose.mkdir(exist_ok=True)
(loose/'First loose.vital').write_text(preset(52));(loose/'Second loose.vital').write_text(preset(53,osc_1_spectral_morph_type=14,pitch_env_type=0))
for i in range(8):(external/f'Folder {i}').mkdir(exist_ok=True)
# 0.3.44 sample picker: the fixture ships ten small samples, scanned at construction.
import struct
samples=fixture/'Content/Samples/Test';samples.mkdir(parents=True,exist_ok=True)
def sample_wav(path):
    frames=2048;pcm=b''.join(struct.pack('<h',int((i/frames*2-1)*8000)) for i in range(frames))
    path.write_bytes(b'RIFF'+struct.pack('<I',36+len(pcm))+b'WAVEfmt '+struct.pack('<IHHIIHH',16,1,1,44100,88200,2,16)+b'data'+struct.pack('<I',len(pcm))+pcm)
for i in range(10):sample_wav(samples/f'Test Sample {i+1}.wav')
env=os.environ.copy();env['MPC_PLUGIN_FOLDER']=str(fixture)
with (out/'results.log').open('w') as log:
    result=subprocess.run([str(exe),args.presets,str(out/'preview-values.json'),str(fixture),str(project/'skins/TUI.json')],env=env,stdout=log,stderr=subprocess.STDOUT)
    empty=out/'no-content';(empty/'Content').mkdir(parents=True,exist_ok=True);bare=os.environ.copy();bare['MPC_PLUGIN_FOLDER']=str(empty)
    log.flush();second=subprocess.run([str(exe),'--no-content',str(out/'init-values.json')],env=bare,stdout=log,stderr=subprocess.STDOUT)
print((out/'results.log').read_text());raise SystemExit(result.returncode or second.returncode)

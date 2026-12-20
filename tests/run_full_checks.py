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
# A bank can carry a wavetable too, and RELOAD must keep it (user request). The name sorts
# after "Test", so the loose-table rows in the checks keep their places.
with zipfile.ZipFile(banks/'Zz Bank.vitalbank','w',compression=zipfile.ZIP_STORED) as z:
    z.writestr('Wavetables/Bank Table.vitaltable',json.dumps({'groups':[{'components':[{'type':'Wave Source','keyframes':[{'position':0,'wave':[0,0.5,0,-0.5]}]}]}]}))
# A .vital-only bank embeds its wavetables and sample in each preset. Another bank also
# carries a .vitaltable and a .wav so both the embedded names and the file match are
# covered, sorted after "Zz Bank" so the existing rows keep their places.
import base64, math, struct
wave_data=base64.b64encode(struct.pack('<2048f',*[math.sin(2*math.pi*i/2048) for i in range(2048)])).decode()
def wave_table(name):
    return {'name':name,'author':'Test','version':'1.0.6','remove_all_dc':False,'full_normalize':False,'groups':[{'components':[{'type':'Wave Source','interpolation':1,'interpolation_style':1,'keyframes':[{'position':0,'wave_data':wave_data}]}]}]}
def embedded_sample(name):
    frames=2048;pcm=[int(8000*math.sin(2*math.pi*i/frames)) for i in range(frames)]
    return {'name':name,'length':frames,'sample_rate':44100,'samples':base64.b64encode(struct.pack('<'+'h'*frames,*pcm)).decode()}
def bank_asset_preset(name,table,sample,cutoff):
    return json.dumps({'synth_version':'1.0.6','preset_name':name,'settings':{'filter_1_cutoff':cutoff,'sample_on':1,'sample':embedded_sample(sample),'wavetables':[wave_table(table),wave_table(table+' 2'),wave_table(table+' 3')]}})
external=fixture/'Content/Storage Tests';external.mkdir(exist_ok=True)
for name,values in [('A small',[31]),('B large',[71,72,73]),('C same size',[81]),('D empty',[])]:
    with zipfile.ZipFile(external/(name+'.vitalbank'),'w',compression=zipfile.ZIP_DEFLATED) as z:
        for i,value in enumerate(values):z.writestr('Presets/'+('Same name' if i==0 else 'Sound '+str(i))+'.vital',preset(value))
(external/'E broken.vitalbank').write_bytes(b'broken bank')
loose=external/'Loose Sounds';loose.mkdir(exist_ok=True)
(loose/'First loose.vital').write_text(preset(52));(loose/'Second loose.vital').write_text(preset(53,osc_1_spectral_morph_type=14,pitch_env_type=0))
for i in range(8):(external/f'Folder {i}').mkdir(exist_ok=True)
# 0.3.44 sample picker: the fixture ships ten small samples, scanned at construction.
samples=fixture/'Content/Samples/Test';samples.mkdir(parents=True,exist_ok=True)
def sample_wav_bytes(frames=2048):
    pcm=b''.join(struct.pack('<h',int((i/frames*2-1)*8000)) for i in range(frames))
    return b'RIFF'+struct.pack('<I',36+len(pcm))+b'WAVEfmt '+struct.pack('<IHHIIHH',16,1,1,44100,88200,2,16)+b'data'+struct.pack('<I',len(pcm))+pcm
def sample_wav(path):path.write_bytes(sample_wav_bytes())
for i in range(10):sample_wav(samples/f'Test Sample {i+1}.wav')
with zipfile.ZipFile(banks/'Zzz Assets Bank.vitalbank','w',compression=zipfile.ZIP_DEFLATED) as z:
    z.writestr('Wavetables/Bank Only Table.vitaltable',json.dumps(wave_table('Bank Only Table')))
    z.writestr('wavetables/Bank Wav Table.wav',sample_wav_bytes())
    z.writestr('Samples/Bank Only Sample.wav',sample_wav_bytes())
    z.writestr('Presets/Bank Assets.vital',bank_asset_preset('Bank Assets','Bank Wave One','Bank Sample',74))
    z.writestr('Presets/Bank Matched.vital',bank_asset_preset('Bank Matched','Bank Only Table','Bank Only Sample',76))
# A pack that keeps its samples beside its sounds: any nested Samples folder is listed, and
# the row names the pack (user request). The name sorts after "Test/" so the rows above it
# keep their places.
pack=fixture/'Content/Zz Pack/Samples';pack.mkdir(parents=True,exist_ok=True)
sample_wav(pack/'Pack Sample.wav')
# Plugin start, not RELOAD (user report): the exact Marula case. A fresh fixture holds a
# .vitaltable in a preset pack's Wavetables folder and in Content/Presets/User/Wavetables,
# and nothing else, so a new plugin must list both by its start scan alone.
startup=out/'startup-content';shutil.rmtree(startup,ignore_errors=True)
for pack in ['Marula Music - Genesis','User']:(startup/f'Content/Presets/{pack}/Wavetables').mkdir(parents=True,exist_ok=True)
table=json.dumps({'groups':[{'components':[{'type':'Wave Source','keyframes':[{'position':0,'wave':[0,0.5,0,-0.5]}]}]}]})
(startup/'Content/Presets/Marula Music - Genesis/Wavetables/Marula Table.vitaltable').write_text(table)
(startup/'Content/Presets/User/Wavetables/User Table.vitaltable').write_text(table)
start_env=os.environ.copy();start_env['MPC_PLUGIN_FOLDER']=str(startup)
env=os.environ.copy();env['MPC_PLUGIN_FOLDER']=str(fixture)
# The C++ surface checks describe the custom skin. When the plain skin is selected
# as the active one in skins/, point them at the custom Gold variant instead.
def custom_skin(name):
    active=project/'skins'/name
    try:
        if '.png' in active.read_text(encoding='utf-8'):return active
    except OSError:pass
    fallback=project/'skins'/name.replace('.json',' Gold.json')
    return fallback if fallback.is_file() else active
skin_docs=out/'skin-documents';skin_docs.mkdir(exist_ok=True)
shutil.copyfile(custom_skin('TUI.json'),skin_docs/'TUI.json')
shutil.copyfile(custom_skin('TUI - Force.json'),skin_docs/'TUI - Force.json')
with (out/'results.log').open('w') as log:
    started=subprocess.run([str(exe),'--startup-tables'],env=start_env,stdout=log,stderr=subprocess.STDOUT)
    result=subprocess.run([str(exe),args.presets,str(out/'preview-values.json'),str(fixture),str(skin_docs/'TUI.json')],env=env,stdout=log,stderr=subprocess.STDOUT)
    empty=out/'no-content';(empty/'Content').mkdir(parents=True,exist_ok=True);bare=os.environ.copy();bare['MPC_PLUGIN_FOLDER']=str(empty)
    log.flush();second=subprocess.run([str(exe),'--no-content',str(out/'init-values.json')],env=bare,stdout=log,stderr=subprocess.STDOUT)
# The main run always exits 1 (six known failures), so a broken start scan must name
# itself here or it would look like the usual baseline.
if started.returncode:print('STARTUP CHECK FAILED: the start scan no longer finds the pack .vitaltable files')
print((out/'results.log').read_text());raise SystemExit(started.returncode or result.returncode or second.returncode)

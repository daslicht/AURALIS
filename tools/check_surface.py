"""Structural and binding checks; the native MPC renderer is not emulated."""
from surface_states import *
from PIL import Image
skin=PROJECT/'skins'
assert len(UI['tabs'])==(6 if GROUP_MODEL else 1)
if GROUP_MODEL:assert [t['tabName'] for t in UI['tabs']]==['HOME','OSC','FILTER','ENV','MOD','FX'],'tab bar'
assert len(VIEWS)==41 and [sum(v['group']==g for v in VIEWS) for g in range(7)]==[4,4,3,6,8,10,6]
assert all(len(v['sections'])<=32 and all(len(s['items'])<=16 for s in v['sections']) for v in VIEWS)
replacement={x['key']:x['value'] for x in UI['replacementStrings']}
assert len(replacement['Parameter '+str(NAMES['Target'])])==429
# 0.0.53 (user request): the parameter browser is hidden on APPEARANCE, so its
# Parameter choice list is no longer referenced by the skin.
assert 'Parameter '+str(NAMES['Parameter']) not in replacement
assert 'Parameter '+str(NAMES['Value']) not in replacement
assert replacement['Parameter '+str(NAMES['voice override'])]==['Kill','Steal']
# 0.0.27 (user report: the Force drew no UI): every bounds object in the shipped
# skin names its rectangle as an "x y w h" string, the shape the SDK documents. A
# tuple written straight into the file became an array, and the host dropped the
# whole document instead of drawing the one cell.
def bounds_shapes(node):
    if isinstance(node,dict):
        if 'acceptsHWFocus' in node:
            if node.get('boundsType')=='Relative':
                assert isinstance(node.get('relativeBounds'),str),node
            else:
                assert isinstance(node.get('bounds'),str) and len(node['bounds'].split())==4,node
        for value in node.values():bounds_shapes(value)
    elif isinstance(node,list):
        for item in node:bounds_shapes(item)
bounds_shapes(UI)
assert len(replacement['Parameter '+str(NAMES['Table Step'])])==512
assert len(replacement['Parameter '+str(NAMES['Favourite Step'])])==512
# 0.0.11 (user request): the SAVE tap lights the button like INIT. The lit frame comes from the
# plugin's own flash readout on a filmstrip underneath, and the transparent button on top must
# stay the widget that takes the tap (the dice uses the same split). Checked up here, before the
# layout-specific assertions below, so neither a broken Q-Link bank nor a later page check can
# hide a broken button.
def press_index(handle,mapping):
    found=re.search(r'Parameter (\d+)',resolve(handle,mapping or {}))
    return int(found[1]) if found else -1
def press_image(name):
    # A wrong reference must read as a broken button, not as a missing file.
    assert (skin/name).is_file(),('save press image missing',name)
    return Image.open(skin/name).convert('RGBA')
LIBRARY_PAGE=[i for i,v in enumerate(VIEWS) if v['chart']=='library'][0]
LIBRARY_STATE=next(values for page,section,values in states() if page==LIBRARY_PAGE)
press=[e for e in expand(tab_entries(LIBRARY_PAGE),LIBRARY_STATE) if e['kind'] in ('Image','Button')]
strip=[e for e in press if e['kind']=='Image' and e['data'].get('imageType')=='FilmStrip'
       and e['data'].get('numFrames')==3 and press_index(e['data']['handleName'],e['mapping'])==NAMES['library_save_flash']]
assert len(strip)==1,('save press filmstrip',len(strip))
save=[e for e in press if e['kind']=='Button' and press_index(e['data']['handleName'],e['mapping'])==NAMES['Save Preset']]
assert len(save)==1,('save button',len(save))
assert save[0]['box']==strip[0]['box'],('save press bounds',save[0]['box'],strip[0]['box'])
strip_w,strip_h=strip[0]['box'][2]-strip[0]['box'][0],strip[0]['box'][3]-strip[0]['box'][1]
strip_image=press_image(strip[0]['data']['image'])
assert strip_image.size==(strip_w,strip_h*3),('save press frames',strip_image.size,(strip_w,strip_h*3))
assert strip_image.getchannel('A').getextrema()!=(0,0),'the press filmstrip must be visible'
assert press_image(save[0]['data']['offImage']).getchannel('A').getextrema()==(0,0),'the button at rest must let the filmstrip show'
assert press_image(save[0]['data']['onImage']).getchannel('A').getextrema()==(255,255),'the pressed image must be visible'
# 0.3.42: the table rows are the data wheel's focus stops, like the LIBRARY rows.
# Each row accepts hardware focus, remaps its Data handle onto Table Step and writes
# its own Select Table Row N on a tap; the separate cursor tile is gone.
TABLE_ROWS=int(re.search(r'kTableRows=(\d+)',(PROJECT/'src/FullSynth.h').read_text(encoding='utf-8')).group(1))
def walk(entries):
    for entry in entries:
        yield entry
        kind=entry['componentData'].get('type')
        if kind in DEFS:yield from walk(DEFS[kind]['componentsData'])
osc=next(i for i,v in enumerate(VIEWS) if v['chart']==0)
table_rows=[e for e in walk(DEFS[f'view-{osc}']['componentsData']) if e['componentData']['type'].startswith('table-row-')]
assert len(table_rows)==TABLE_ROWS,len(table_rows)
for number,entry in enumerate(table_rows):
    assert entry['bounds']['acceptsHWFocus']=='Yes',number
    remap={p['key']:p['value'] for p in entry['handle remapping']['map']}
    assert remap['Data']=='WithName[Table Step]/Parameter '+str(NAMES['Table Step']),(number,remap)
    definition=DEFS[entry['componentData']['type']]
    assert [a['handleName'] for a in definition['actions']]==['Parameter '+str(NAMES['Select Table Row %d'%(number+1)])],(number,definition['actions'])
    assert any(c['componentData']['type']=='Knob' for c in definition['componentsData']),number
assert 'table-cursor' not in DEFS
# 0.3.44: the SAMPLE page's file fader is the same six-row picker, on its own step.
SAMPLE_ROWS=int(re.search(r'kSampleRows=(\d+)',(PROJECT/'src/FullSynth.h').read_text(encoding='utf-8')).group(1))
assert len(replacement['Parameter '+str(NAMES['Sample Step'])])==512
sample_page=next(i for i,v in enumerate(VIEWS) if v['title']=='Sample')
sample_def=DEFS[f'view-{sample_page}']
sample_rows=[e for e in walk(sample_def['componentsData']) if e['componentData']['type'].startswith('sample-row-')]
assert len(sample_rows)==SAMPLE_ROWS,len(sample_rows)
for number,entry in enumerate(sample_rows):
    assert entry['bounds']['acceptsHWFocus']=='Yes',number
    remap={p['key']:p['value'] for p in entry['handle remapping']['map']}
    assert remap['Data']=='WithName[Sample Step]/Parameter '+str(NAMES['Sample Step']),(number,remap)
    definition=DEFS[entry['componentData']['type']]
    assert [a['handleName'] for a in definition['actions']]==['Parameter '+str(NAMES['Select Sample Row %d'%(number+1)])],(number,definition['actions'])
    assert any(c['componentData']['type']=='Knob' for c in definition['componentsData']),number
sample_file='Parameter '+str(NAMES['Sample File'])
assert not any(sample_file in pair['value'] for e in walk(sample_def['componentsData']) for pair in e['handle remapping']['map']),'the sample file fader is gone'
# 0.3.55 (user request): HOME has no bank readout, a centred macro row and a
# centred Master caption. Kept before the Q-Link checks: the Force Q-Link map
# has a pre-existing failure, and it must not hide the HOME layout on the target.
home_children=DEFS['view-0']['componentsData']
assert not any(e['componentData']['name'] in ('Active bank','Bank') for e in home_children),'HOME bank labels'
macros=sorted((e for e in home_children if e['componentData']['type']=='home-macro-knob'),key=lambda e:list(map(int,e['bounds']['bounds'].split())))
macro_w=293 if GROUP_MODEL else 229
step=macro_w+12
macro_boxes=[list(map(int,e['bounds']['bounds'].split())) for e in macros]
assert len(macros)==4,('HOME macros',len(macros))
assert [b[0] for b in macro_boxes]==[24+step*col for col in range(4)],'HOME macro columns'
assert all(b[2]==macro_w and b[3]==178 for b in macro_boxes),'HOME macro cells'
macro_def=DEFS['home-macro-knob']
for child in macro_def['componentsData']:
    data=child['componentData']['data'];box=list(map(int,child['bounds']['bounds'].split()))
    if child['componentData']['name']=='name':
        assert 'horizontallyCentred' in data['textStyle']['justification'],'HOME macro name'
        assert box[0]==0 and box[2]==macro_w,'HOME macro name bounds'
    if child['componentData']['name']=='knob':assert abs(box[0]+box[2]/2-macro_w/2)<=.5,'HOME macro knob'
master=[e for e in home_children if e['componentData']['type']=='home-master-fader']
assert len(master)==1,('HOME Master',len(master))
master_w=list(map(int,master[0]['bounds']['bounds'].split()))[2]
master_def=DEFS['home-master-fader']
for child in master_def['componentsData']:
    data=child['componentData']['data'];box=list(map(int,child['bounds']['bounds'].split()))
    if child['componentData']['name']=='name':
        assert 'horizontallyCentred' in data['textStyle']['justification'],'HOME Master name'
        assert box[0]==0 and box[2]==master_w,'HOME Master name bounds'
    if child['componentData']['name']=='fader':assert box[0]+box[2]/2==master_w/2,'HOME Master fader'
frames=[list(map(int,e['bounds']['bounds'].split())) for e in home_children if e['componentData']['name']=='Q-Link frame']
if frames:
    macro_frame=next(b for b in frames if b[2]>500)
    master_frame=next(b for b in frames if b[2]<500 and b[1]>200)
    assert macro_frame[1]+macro_frame[3]<=master_frame[1],('HOME Q-Link frames overlap',macro_frame,master_frame)
mapping=json.loads((skin/('Q-Links - Force.json' if GROUP_MODEL else 'Q-Links.json')).read_text())['Screen Mode Q-Links']['map']
if GROUP_MODEL:
    # One Q-Link map per tab, each bound to its group slots, so a knob names
    # the group it belongs to instead of a shared page model. The schema needs
    # all sixteen keys; the Force's first 8-knob bank is Q-Links 1..8 under Row.
    assert len(mapping)==6 and all(m['Bank Direction']=='Row' for m in mapping)
    for g,m in enumerate(mapping):
        assert m['Tab']==g+1 and len(m['Q-Links'])==16,(g,len(m['Q-Links']))
        for slot in range(8):assert m['Q-Links'][f'Q-Link {slot+1}']==NAMES[f'Group {g} Slot {slot+1}'],(g,slot)
        for slot in range(8,16):assert m['Q-Links'][f'Q-Link {slot+1}']==-1,(g,slot)
else:
    assert len(mapping)==1 and mapping[0]['Bank Direction']=='RowTopDown'
    for slot in range(16):
        row,col=divmod(slot,4);assert mapping[0]['Q-Links'][f'Q-Link {13+col-row*4}']==NAMES[f'UI Control {slot+1}']
image_cache={}
def image_size(name):
    if name not in image_cache:image_cache[name]=Image.open(skin/name).size
    return image_cache[name]
def parameter(h,mapping):
    h=resolve(h,mapping);m=re.search(r'Parameter (\d+)',h)
    assert m,('Unresolved native handle',h)
    n=int(m[1]);assert 0<=n<len(PARAMS) and n!=NAMES['Full Engine'];return n
checked=0
for page,section,values in states():
    leaves=expand(tab_entries(page),values);checked+=1
    # 0.3.54 (user request): the Force ENV tabs have no heading, version or
    # selected-module readout, and their nine controls fill the page at 134x548.
    # Kept here, before the older page assertions below, so this layout cannot
    # regress behind an unrelated earlier failure.
    if GROUP_MODEL and VIEWS[page]['group']==3:
        assert not any(e['kind']=='Label' and (e['componentData']['name'] in ('ENVELOPE','Selected module') or e['componentData']['name'].startswith('AURALIS')) for e in leaves),(page,'Force ENV header')
        env_controls=sorted((e for e in leaves if e['kind'] in ('env-long-fader','env-mini-knob')),key=lambda e:e['box'])
        assert len(env_controls)==9,(page,len(env_controls))
        assert [e['box'][0] for e in env_controls]==[24+136*col for col in range(9)],(page,'Force ENV columns')
        assert all(e['box'][1]==72 and e['box'][2]-e['box'][0]==134 and e['box'][3]-e['box'][1]==548 for e in env_controls),(page,'Force ENV cells')
        env_strips=[e for e in leaves if e['kind']=='Knob' and e['componentData']['data'].get('knobType')=='FilmStrip' and e['name'] in ('fader','knob')]
        assert sorted((e['box'][2]-e['box'][0],e['box'][3]-e['box'][1]) for e in env_strips)==[(64,430)]*4+[(96,96)]*5,(page,'Force ENV strip sizes')
        assert all(image_size(e['componentData']['data']['filmStrip'])==(e['box'][2]-e['box'][0],(e['box'][3]-e['box'][1])*127) for e in env_strips),(page,'Force ENV filmstrips')
        env_fonts=sorted(e['componentData']['data']['textStyle']['font']['height'] for e in leaves if e['kind']=='Label' and e['name'] in ('name','value'))
        assert env_fonts==[20]*9+[24]*9,(page,'Force ENV caption sizes',env_fonts)
    for e in leaves:
        d=e['data'];kind=e['kind'];x,y,r,b=e['box'];w,h=r-x,b-y
        if kind=='Label':assert d['type']!='Text'
        for field,value in d.items():
            if isinstance(value,str) and (field=='handleName' or field.endswith('Handle') or field=='dataHandle'):
                p=parameter(value,e['mapping'])
                if kind=='Envelope':assert 'Parameter '+str(p) not in replacement
        if kind=='Button':
            assert w>=64 and h>=52,(e['name'],w,h)
            for name in ['onImage','offImage']:assert image_size(d[name])==(w,h)
            p=parameter(d['handleName'],e['mapping'])
            if p==NAMES['UI Page']:assert d['numButtonsInGroup']==len(VIEWS) and 0<=d['buttonId']<len(VIEWS)
            if p==NAMES['UI Group']:assert d['numButtonsInGroup']==7
            if GROUP_MODEL and any(p==NAMES[f'Group {g} Section'] for g in range(7)):
                assert d['numButtonsInGroup']==8 and 0<=d['buttonId']<7,(e['name'],d['buttonId'],d['numButtonsInGroup'])
        if kind=='Knob':
            # The ValueSlider draws only the value text, so its bounds are a text box
            # of any size; every other knob is a film strip at a native control size.
            if d.get('knobType')=='FilmStrip':
                assert image_size(d['filmStrip'])==(w,h*d['numFrames'])
                # 0.3.54 (user request): the Force ENV pages use the freed header
                # height for a 430 px fader and a 96 px rotary; both filmstrips are
                # generated at exactly these sizes.
                assert (w,h) in [(112,112),(280,56),(56,112),(120,52),(150,52),(300,56),(120,120),(372,64),(56,56),(64,64),(84,84),(72,72),(64,430),(96,96)],(e['name'],w,h)
    if VIEWS[page]['group']==1 and isinstance(VIEWS[page]['chart'],int) and section==0:
        segments=[e for e in leaves if e['name'].startswith('wave column')]
        left=min(e['box'][0] for e in segments);right=max(e['box'][2] for e in segments)
        top=min(e['box'][1] for e in segments);bottom=max(e['box'][3] for e in segments)
        assert (right-left)*9==(bottom-top)*16 and right-left==384,'Oscillator graph must be exactly 16:9'
    if page==23 and section==0:
        assert len([e for e in leaves if e['name']=='Effect switch'])==9,'FX overview must expose all nine effects'
if GROUP_MODEL:
    # One source per page: a regular Force page must switch on its own group's
    # 8-step section handle alone (its strip writes that one), the MATRIX and the
    # pickers on UI Section alone. Two handles for one section jumped back and forth.
    for page,section,values in states():
        only=dict(values);strip=f"Group {VIEWS[page]['group']} Section"
        if VIEWS[page]['chart'] in ('mxtable','pickgroup','picktarget'):only[NAMES[strip]]=PARAMS[NAMES[strip]]['default']/7
        else:only[NAMES['UI Section']]=PARAMS[NAMES['UI Section']]['default']/31
        leaves=expand(tab_entries(page),only)
        assert any(e['kind']=='Label' and 64<=e['box'][1]<568 for e in leaves),(page,section,'section must follow exactly one handle')
result=audit();assert not result['errors'],result['errors']
print(f'PASS: {len(VIEWS)} module views / {checked} states, seven footer groups, all nine FX, exact 16:9 oscillator graphs, native-size controls, table and sample rows on the data wheel focus, complete bindings, Q-Link map, no control under the Q-Link sidebar and no label/control collisions')

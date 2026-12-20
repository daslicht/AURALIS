// SPDX-License-Identifier: GPL-3.0-or-later
#include "AssetValidation.h"
#include "BankArchive.h"
#include <fstream>

namespace {
// The style tag in the bytes that start at the file's top level. Vital writes
// `preset_style` beside `preset_name`, in front of the settings. The comment in front
// of it may hold escaped quotes and even the key itself, so only an unescaped key before
// `settings` counts, and the last one wins. A file without one has no style.
inline std::string presetStyleIn(const uint8_t* data,size_t size){
    const std::string text(reinterpret_cast<const char*>(data),size);
    const size_t end=text.find("\"settings\"");
    const size_t stop=end==std::string::npos?text.size():end;
    const std::string key="\"preset_style\"";
    size_t at=std::string::npos;
    for(size_t p=text.find(key);p!=std::string::npos&&p<stop;p=text.find(key,p+1)){
        size_t backslashes=0;
        for(size_t q=p;q>0&&text[q-1]=='\\';--q)++backslashes;
        if(backslashes%2==0)at=p;
    }
    if(at==std::string::npos)return {};
    const size_t colon=text.find(':',at+key.size());
    if(colon==std::string::npos||colon>=stop)return {};
    const size_t open=text.find('"',colon);
    if(open==std::string::npos||open>=stop)return {};
    std::string value;
    for(size_t i=open+1;i<stop;++i){
        const char c=text[i];
        if(c=='"')break;
        if(c=='\\'&&i+1<stop){value+=text[++i];continue;}
        value+=c;
    }
    return value;
}
// Read up to the settings instead of a fixed prefix: a long comment would push the tag
// past a fixed size, and the cache (size and write time) would keep that miss forever.
// A preset is at most a few hundred megabytes; the loop stops at the tag or 1 MiB.
inline std::string readPresetStyleTag(const std::string& path){
    std::ifstream in(path,std::ios::binary);
    if(!in)return {};
    std::string head;
    char buffer[65536];
    while(head.find("\"settings\"")==std::string::npos&&head.size()<1024*1024){
        in.read(buffer,sizeof(buffer));
        if(in.gcount()<=0)break;
        head.append(buffer,size_t(in.gcount()));
    }
    return presetStyleIn(reinterpret_cast<const uint8_t*>(head.data()),head.size());
}
}
// The style of one preset: loose files are read from their own top, and an archive
// entry from its first 16 KiB (0.0.37: the four named banks filter like the loose
// presets, without unpacking a bank's wavetables). A broken entry has no style.
inline std::string Vitaleon::assetStyle(const Asset& asset){
    if(asset.entry.empty())return readPresetStyleTag(asset.path);
    try{
        // Stop where the loose reader stops, not at a fixed size: an entry whose comment
        // pushes the tag past 16 KiB would keep the miss in the index forever.
        for(size_t limit=16384;limit<=1024*1024;limit*=4){
            BankArchive bank(asset.path);
            const auto bytes=bank.extractPrefix(asset.entry,limit);
            const std::string text(reinterpret_cast<const char*>(bytes.data()),bytes.size());
            if(text.find("\"settings\"")!=std::string::npos||bytes.size()<limit||limit>=1024*1024)
                return presetStyleIn(bytes.data(),bytes.size());
        }
        return {};
    }catch(const std::exception&){return {};}
}

namespace {
// A wavetable or a sample may sit in any subfolder of Content: a loose type folder, a
// Factory folder, or the Wavetables/Samples folder a preset pack ships beside its sounds
// (Content/Presets/<pack>/Wavetables). The folder that names the type decides what a bare
// WAV is; .vitaltable and .vitallfo are a table and an LFO shape wherever they lie.
inline void lowerText(std::string& text){for(char& c:text)c=char(std::tolower((unsigned char)c));}
inline bool folderNamed(const std::filesystem::path& folder,const char* name){
    std::string leaf=folder.filename().string();lowerText(leaf);return leaf==name;
}
// The nearest folder named after the type, at or above the file and inside Content.
inline std::filesystem::path typedFolder(const std::filesystem::path& file,const std::filesystem::path& content,const char* name){
    for(auto folder=file.parent_path();!folder.empty()&&folder!=content&&folder!=folder.parent_path();folder=folder.parent_path())
        if(folderNamed(folder,name))return folder;
    return {};
}
// 1 wavetable, 2 sample, 3 LFO shape, 0 none of these lists.
inline int contentAssetGroup(const std::filesystem::path& file,const std::filesystem::path& content){
    std::string extension=file.extension().string();lowerText(extension);
    if(extension==".vitaltable")return 1;
    if(extension==".vitallfo")return 3;
    if(extension!=".wav")return 0;
    // A WAV in a Wavetables folder is a table and every other WAV a sample, so a sample in
    // a new subfolder is never missing from the list.
    return typedFolder(file,content,"wavetables").empty()?2:1;
}
// The list label: the path below the folder that names the type, and one folder above it
// for a nested type folder, so a pack's table reads "Pack/Table" and not
// "Wavetables/Table". Loose tables keep the label they had ("Factory/Table").
inline std::string contentAssetLabel(const std::filesystem::path& file,const std::filesystem::path& content,int group){
    const char* name=group==1?"wavetables":group==2?"samples":"lfos";
    const auto folder=typedFolder(file,content,name);
    if(folder.empty())return file.lexically_relative(content).generic_string();
    const std::string tail=file.lexically_relative(folder).generic_string();
    const auto above=folder.lexically_relative(content).parent_path();
    return above.empty()?tail:above.filename().generic_string()+"/"+tail;
}
}

inline void Vitaleon::scanAssets(){
    assets_[0].push_back({"Built-in / current",""});
    // Loose presets keep their own root: a preset's label is its identity in
    // Favourites.json and PresetStyles.json, so it stays the path below Content/Presets.
    // The root is canonical, so an alias such as /var on macOS matches the browser's paths.
    std::error_code ec;
    const auto presets=std::filesystem::canonical(mpc::contentPath("Presets"),ec);
    if(!ec)for(std::filesystem::recursive_directory_iterator it(presets,std::filesystem::directory_options::skip_permission_denied,ec),end;it!=end&&assets_[0].size()<4096;it.increment(ec)){
        if(ec){ec.clear();continue;}if(!it->is_regular_file(ec)){ec.clear();continue;}
        std::string extension=it->path().extension().string();lowerText(extension);
        if(extension==".vital")assets_[0].push_back({it->path().lexically_relative(presets).generic_string(),it->path().string()});
    }
    // The three file lists are built into local vectors and swapped in, so no live list is
    // written while another thread reads it.
    std::array<std::vector<Asset>,4> files;
    scanContent(files);
    const std::string warning=scanBanks(files);
    // A bank carries presets too: they join the list the loose presets are already in.
    for(auto& asset:files[0]){if(assets_[0].size()>=4096)break;assets_[0].push_back(std::move(asset));}
    for(int group=1;group<4;++group){
        std::vector<Asset> list;
        list.reserve(files[size_t(group)].size()+1);
        list.push_back({"Built-in / current","","","Built-in / current",""});
        list.insert(list.end(),files[size_t(group)].begin(),files[size_t(group)].end());
        finishAssets(list,"Loose presets");
        assets_[size_t(group)].swap(list);
    }
    finishAssets(assets_[0],"Loose presets");
    if(!warning.empty()){std::lock_guard<std::mutex> state(stateMutex_);loadMessage_=warning;}
    readPresetStyles(false);
}
// One walk of Content fills the three file lists (index 1..3 of `groups`), so a table or a
// sample in a new subfolder is found without a setting of its own. The caller owns the
// vectors: nothing here touches a live list or a lock, so a walk can run next to a reader.
// Bank archives are read by scanBanks(), so their folder is skipped here.
inline void Vitaleon::scanContent(std::array<std::vector<Asset>,4>& groups,int onlyGroup){
    const std::filesystem::path content(mpc::contentFolder());
    std::error_code ec;
    if(!std::filesystem::is_directory(content,ec))return;
    for(std::filesystem::recursive_directory_iterator it(content,std::filesystem::directory_options::skip_permission_denied,ec),end;it!=end;it.increment(ec)){
        if(ec){ec.clear();continue;}
        if(it->is_directory(ec)){if(folderNamed(it->path(),"banks"))it.disable_recursion_pending();ec.clear();continue;}
        if(!it->is_regular_file(ec)){ec.clear();continue;}
        const int group=contentAssetGroup(it->path(),content);
        if(group<1||group>3||(onlyGroup&&group!=onlyGroup)||groups[size_t(group)].size()>=4095)continue;
        groups[size_t(group)].push_back({contentAssetLabel(it->path(),content,group),it->path().string()});
    }
}
// Bank entries join the same lists: a .vitaltable is a table, a .wav a table when its own
// path names a Wavetables folder and a sample otherwise, .vitallfo an LFO shape and .vital a
// preset. Returns a warning for the caller's status line.
inline std::string Vitaleon::scanBanks(std::array<std::vector<Asset>,4>& groups,int onlyGroup){
    std::string warning;
    std::error_code ec;
    const auto root=std::filesystem::canonical(mpc::contentPath("Banks"),ec);
    if(ec)return warning;
    for(std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;it!=end;it.increment(ec)){
        if(ec){ec.clear();continue;}
        if(!it->is_regular_file(ec)){ec.clear();continue;}
        std::string extension=it->path().extension().string();lowerText(extension);
        if(extension!=".vitalbank"&&extension!=".zip")continue;
        try{const BankArchive bank(it->path().string());for(const auto& entry:bank.entries()){
            std::string type=std::filesystem::path(entry.name).extension().string();lowerText(type);
            int group=type==".vital"?0:type==".vitaltable"?1:type==".vitallfo"?3:type==".wav"?2:-1;
            if(group==2){
                // A WAV inside a Wavetables folder is a table (the same rule as the
                // loose scan), compared without case so a bank spelling cannot hide it.
                for(auto folder=std::filesystem::path(entry.name).parent_path();!folder.empty()&&folder!=folder.parent_path();folder=folder.parent_path())
                    if(folderNamed(folder,"wavetables")){group=1;break;}
            }
            if(group<0||group>3||(onlyGroup&&group!=onlyGroup)||groups[size_t(group)].size()>=4095)continue;
            groups[size_t(group)].push_back({it->path().stem().string()+" / "+entry.name,it->path().string(),entry.name});}}
        catch(const std::exception& e){warning=std::string("Bank skipped: ")+it->path().filename().string()+": "+e.what();}
    }
    return warning;
}
// Sort order, display name and the bank column of one list: shared by the start scan and
// RELOAD, so both produce the same rows.
inline void Vitaleon::finishAssets(std::vector<Asset>& list,const char* looseBank){
    if(list.empty())return;
    std::sort(list.begin()+1,list.end(),[](const Asset& a,const Asset& b){return a.label<b.label;});
    for(auto& asset:list){
        asset.name=asset.path.empty()?asset.label:std::filesystem::path(asset.entry.empty()?asset.path:asset.entry).stem().string();
        asset.bank=asset.entry.empty()?looseBank:std::filesystem::path(asset.path).stem().string();
    }
}
// Beside Favourites.json, not in Content: the index is this device's runtime state,
// and a build that ships a Content folder must never overwrite it with the styles a
// developer machine with one preset saw.
inline std::string Vitaleon::presetStylesPath(){return mpc::pluginFolder()+"/PresetStyles.json";}
// 0.0.36 (user request): the LIBRARY list and the dice filter by the style in the
// preset file. Reading every preset at each plugin start would cost seconds on the
// Force's storage, so the scan keeps an index beside the category list: a file whose
// size and write time did not move keeps its style, and the index is rewritten only
// when something moved. Deleting the file simply rebuilds it; a broken one is redone.
inline bool Vitaleon::readPresetStyles(bool force){
    // The service thread and a category set on the host thread may both read: one at a
    // time keeps the two index writes from sharing a temp file (0.0.40).
    std::lock_guard<std::mutex> guard(stylesMutex_);
    struct Cached {long long size;long long stamp;std::string style;};
    std::map<std::string,Cached> cached;
    std::vector<uint8_t> bytes;
    if(mpc::readFile(presetStylesPath(),bytes)){
        try{const Json state=Json::parse(bytes.begin(),bytes.end());
            if(state.is_object()&&state.value("format",0)==1&&state.count("files"))
                for(auto it=state.at("files").begin();it!=state.at("files").end();++it){
                    const Json& entry=it.value();
                    if(entry.is_array()&&entry.size()==3&&entry[0].is_string()&&entry[1].is_number_integer()&&entry[2].is_number_integer())
                        cached[it.key()]={entry[1].get<long long>(),entry[2].get<long long>(),entry[0].get<std::string>()};
                }
        }catch(const std::exception&){/* a broken index is rebuilt below */}
    }
    Json fresh=Json::object();
    std::map<std::string,std::string> styles;
    bool changed=false,complete=true;
    for(auto& asset:assets_[0]){
        std::error_code ec;
        const auto size=std::filesystem::file_size(asset.path,ec);
        const auto stamp=std::filesystem::last_write_time(asset.path,ec);
        const bool onDisk=!ec;
        const long long sizeOnDisk=onDisk?static_cast<long long>(size):0,written=onDisk?stamp.time_since_epoch().count():0;
        const auto found=cached.find(asset.label);
        if(onDisk&&found!=cached.end()&&found->second.size==sizeOnDisk&&found->second.stamp==written){
            styles[asset.label]=found->second.style;
        }else if(force){
            styles[asset.label]=onDisk?assetStyle(asset):std::string();changed=true;
        }else{
            // The first start after a boot must not make the host wait: the read is left to
            // the service loop, which refreshes the list once it is done (0.0.39).
            complete=false;continue;
        }
        fresh[asset.label]=Json::array({styles[asset.label],sizeOnDisk,written});
    }
    {std::lock_guard<std::mutex> lock(categoryMutex_);presetStyle_=std::move(styles);}
    categoryRevision_.fetch_add(1,std::memory_order_relaxed);
    if(!complete){
        // The idle service loop reads them: no request, because its request path parks
        // the engine, and a read must not silence a held note (0.0.40).
        stylesPending_.store(true,std::memory_order_relaxed);
        return false;
    }
    if(int(fresh.size())!=int(cached.size()))changed=true;
    if(!changed||fresh.empty())return true;
    // Temp file and rename, like Favourites.json: a power cut leaves the old index and
    // the next start reads the styles again instead of failing.
    const std::string path=presetStylesPath(),temp=path+".tmp",text=Json{{"format",1},{"files",fresh}}.dump();
    std::FILE* file=std::fopen(temp.c_str(),"wb");
    if(file==nullptr)return true;
    const bool written=std::fwrite(text.data(),1,text.size(),file)==text.size();
    std::fclose(file);
    if(written&&std::rename(temp.c_str(),path.c_str())==0)return true;
    std::remove(temp.c_str());
    return true;
}
// The service thread owns this read (0.0.39): the Force measured 5.2 s cold for the
// 425 presets, and the host must not wait for it while the plugin opens. Until it is
// done the LIBRARY shows All; then the list refreshes once, on the service thread.
inline void Vitaleon::ensureStylesReady(){
    if(!stylesPending_.exchange(false,std::memory_order_relaxed))return;
    readPresetStyles(true);
}
inline void Vitaleon::serviceStyles(){
    if(!stylesPending_.exchange(false,std::memory_order_relaxed))return;
    readPresetStyles(true);
    refreshLibrary();
    browserDisplayDirty_.store(true);
}
inline std::vector<uint8_t> Vitaleon::readAssetBytes(const Asset& asset){
    if(!asset.entry.empty()){BankArchive bank(asset.path);return bank.extract(asset.entry);}
    std::error_code ec;auto size=std::filesystem::file_size(asset.path,ec);
    vitaleon_assets::require(!ec&&size<=64*1024*1024,"Asset missing or larger than 64 MiB");
    std::vector<uint8_t> bytes;vitaleon_assets::require(mpc::readFile(asset.path,bytes),"Cannot read asset");return bytes;
}
inline Vitaleon::Json Vitaleon::readAsset(const Asset& asset){
    auto bytes=readAssetBytes(asset);Json j=Json::parse(bytes.begin(),bytes.end());vitaleon_assets::tree(j);return j;
}
inline void Vitaleon::defaultTables(){
    savedAssets_["wavetables"]=Json::array();
    for(int o=0;o<3;++o){auto* table=engine_->getWavetable(o);
        WavetableCreator creator(table);creator.initPredefinedWaves();creator.setName("");creator.render();savedAssets_["wavetables"].push_back(creator.stateToJson());
    }
}
// The names the current embedded table and sample carry, for the pickers when no
// file of the list matches (a bank preset usually embeds them and has no .vitaltable
// or .wav entry). Empty means the ticket stands for the built-in current sound.
inline std::string Vitaleon::currentTableName(int oscillator){
    std::lock_guard<std::mutex> lock(stateMutex_);
    const auto flag=savedAssets_.find("embedded_tables");
    if(flag==savedAssets_.end()||!flag->is_boolean()||!flag->get<bool>())return {};
    const auto tables=savedAssets_.find("wavetables");
    if(tables==savedAssets_.end()||!tables->is_array()||oscillator<0||size_t(oscillator)>=tables->size())return {};
    const auto& table=(*tables)[size_t(oscillator)];
    if(!table.is_object())return {};
    const auto name=table.find("name");
    return name!=table.end()&&name->is_string()?name->get<std::string>():std::string();
}
inline std::string Vitaleon::currentSampleName(){
    std::lock_guard<std::mutex> lock(stateMutex_);
    const auto flag=savedAssets_.find("embedded_sample");
    if(flag==savedAssets_.end()||!flag->is_boolean()||!flag->get<bool>())return {};
    const auto sample=savedAssets_.find("sample");
    if(sample==savedAssets_.end()||!sample->is_object())return {};
    const auto name=sample->find("name");
    return name!=sample->end()&&name->is_string()?name->get<std::string>():std::string();
}
inline void Vitaleon::loadTable(int oscillator,const Json& table){
    vitaleon_assets::table(table);
    if(savedAssets_.count("wavetables")&&savedAssets_["wavetables"].size()==3&&savedAssets_["wavetables"][oscillator]==table)return;
    WavetableCreator creator(engine_->getWavetable(oscillator));creator.jsonToState(table);
    savedAssets_["wavetables"][oscillator]=creator.stateToJson();
}
inline void Vitaleon::loadCurve(LineGenerator* curve,const Json& data){vitaleon_assets::curve(data);curve->jsonToState(data);}
inline void Vitaleon::loadSampleState(const Json& data,const vitaleon_assets::SampleData* decoded){
    // The saved PCM is the exact input used for the current band-limited sample.
    // Reuse its prepared buffers when another preset embeds identical data.
    if(savedAssets_.count("sample")&&savedAssets_["sample"]==data)return;
    vitaleon_assets::SampleData owned;
    if(!decoded){owned=vitaleon_assets::sample(data);decoded=&owned;}
    const auto& sample=*decoded;auto* target=engine_->getSample();
    if(sample.right.empty())target->loadSample(sample.left.data(),int(sample.left.size()),sample.rate);
    else target->loadSample(sample.left.data(),sample.right.data(),int(sample.left.size()),sample.rate);
    target->setName(sample.name);savedAssets_["sample"]=data;
}
inline void Vitaleon::captureAssets(){
    if(!savedAssets_.count("sample")){
        auto* sample=engine_->getSample();int count=sample->originalLength();Json data={{"name",sample->getName()},{"length",count},{"sample_rate",sample->sampleRate()}};
        for(int ch=0;ch<(sample->isStereo()?2:1);++ch){std::vector<int16_t> pcm(count);vital::utils::floatToPcmData(pcm.data(),sample->originalBuffer(ch!=0),count);data[ch?"samples_stereo":"samples"]=Base64::toBase64(pcm.data(),pcm.size()*2).toStdString();}
        loadSampleState(data);
    }
    savedAssets_["lfos"]=Json::array();savedAssets_["line_mappings"]=Json::array();
    for(int i=0;i<8;++i)savedAssets_["lfos"].push_back(engine_->getLfoSource(i)->stateToJson());
    for(int i=0;i<64;++i)savedAssets_["line_mappings"].push_back(engine_->getModulationBank().atIndex(i)->modulation_processor->lineMapGenerator()->stateToJson());
}
inline void Vitaleon::restoreAssets(const Json& state,bool tables,bool samples){
    if(tables&&state.count("wavetables")){vitaleon_assets::require(state["wavetables"].size()==3,"Expected three wavetables");for(int i=0;i<3;++i)loadTable(i,state["wavetables"][i]);}
    if(samples&&state.count("sample")&&!state["sample"].is_null())loadSampleState(state["sample"]);
    if(state.count("lfos")){vitaleon_assets::require(state["lfos"].size()<=8,"Too many LFOs");for(size_t i=0;i<state["lfos"].size();++i)loadCurve(engine_->getLfoSource(int(i)),state["lfos"][i]);}
    if(state.count("line_mappings")){vitaleon_assets::require(state["line_mappings"].size()<=64,"Too many mappings");for(size_t i=0;i<state["line_mappings"].size();++i)loadCurve(engine_->getModulationBank().atIndex(int(i))->modulation_processor->lineMapGenerator(),state["line_mappings"][i]);}
    // One place copies every piece of preset metadata the chunk carries: a key left out
    // here is dropped on the next project reload (comments and preset_style were).
    captureAssets();for(const char* key:{"preset_name","author","comments","preset_style"}){if(state.count(key))savedAssets_[key]=state[key];else savedAssets_.erase(key);}
    // The project chunk keeps whether the current tables/sample came from the preset
    // itself or from the built-in waves, so the pickers can name them again on restore.
    // A chunk from an older build has no flags: infer them from the stored assets (the
    // built-in tables carry no name and the default sample is "White Noise"), so old
    // projects of bank presets stop showing Built-in / current too.
    for(const char* key:{"embedded_tables","embedded_sample"}){
        if(state.count(key)){if(state[key].is_boolean())savedAssets_[key]=state[key];else savedAssets_.erase(key);continue;}
        bool embedded=false;
        if(std::string(key)=="embedded_tables"){
            const auto tables=savedAssets_.find("wavetables");
            if(tables!=savedAssets_.end()&&tables->is_array())for(const auto& table:*tables)
                if(table.is_object()&&table.count("name")&&table["name"].is_string()&&!table["name"].get<std::string>().empty()){embedded=true;break;}
        }else{
            const auto sample=savedAssets_.find("sample");
            if(sample!=savedAssets_.end()&&sample->is_object()&&sample->count("name")&&(*sample)["name"].is_string()){
                const std::string name=(*sample)["name"].get<std::string>();embedded=!name.empty()&&name!="White Noise";}
        }
        savedAssets_[key]=embedded;
    }
    // The project carries the macro names with the sound; an older project has none and
    // keeps the names the controls were built with. loadPreset() puts a preset's own
    // names on top of this, because Vital keeps them outside the settings block.
    macroNamesSet_=state.count("macro_names")&&state["macro_names"].is_array();
    for(int i=0;i<4;++i)macroNames_[size_t(i)]="Macro "+std::to_string(i+1);
    if(macroNamesSet_){
        const auto& names=state["macro_names"];
        for(int i=0;i<4&&i<int(names.size());++i)
            if(names[size_t(i)].is_string())macroNames_[size_t(i)]=cleanMacroName(names[size_t(i)].get<std::string>(),i);
        savedAssets_["macro_names"]=Json(macroNames_);
    }else savedAssets_.erase("macro_names");
    applyMacroNames();
    curveSelectionChanged_.store(true);
}
inline std::string Vitaleon::cleanMacroName(const std::string& raw,int index){
    // A macro name is a display name of a control, so it has to survive one line: breaks,
    // tabs and control bytes become a single space, edges and doubles are dropped.
    std::string cleaned;bool space=false;
    for(unsigned char c:raw){
        if(c<32||c==127||c==' '){space=!cleaned.empty();continue;}
        if(space){cleaned+=' ';space=false;}
        cleaned+=char(c);
    }
    // 18 bytes fit one HOME cell beside its dial; a cut must not split a UTF-8 character.
    constexpr size_t kMaxBytes=18;
    if(cleaned.size()>kMaxBytes){size_t end=kMaxBytes;while(end>0&&(uint8_t(cleaned[end])&0xc0)==0x80)--end;cleaned.resize(end);}
    while(!cleaned.empty()&&cleaned.back()==' ')cleaned.pop_back();
    if(cleaned.empty())return "Macro "+std::to_string(index+1);
    return cleaned;
}
inline void Vitaleon::applyMacroNames(){
    // Same renaming path the Q-Link slots use: the host re-reads the parameter names and
    // the slot captions follow in the service thread.
    for(int i=0;i<4;++i){
        const int index=controlIndex("macro_control_"+std::to_string(i+1));
        if(index<0)continue;
        const std::string& wanted=macroNamesSet_?macroNames_[size_t(i)]:macroDeclared_[size_t(i)];
        auto& target=params_[size_t(index)];
        if(target.name!=wanted)target.name=wanted;
    }
    slotNamesDirty_.store(true,std::memory_order_relaxed);
}
inline void Vitaleon::loadPreset(const Json& preset,const std::string& sourceLabel){
    using namespace vitaleon_assets;
    tree(preset);
    require(preset.is_object()&&preset.count("settings")&&preset["settings"].is_object(),"Not a Vital preset");
    const auto& s=preset["settings"];const std::string version=preset.value("synth_version",std::string("unknown"));
    const bool ownTables=s.count("wavetables")&&s["wavetables"].is_array();
    const bool ownSample=s.count("sample")&&!s["sample"].is_null();
    bool modernStacks=LoadSave::compareVersionStrings(version,"1.5.0")>=0;
    for(int o=1;o<=3;++o)modernStacks|=s.count("osc_"+std::to_string(o)+"_spectral_morph_phase")!=0;
    // Tolerant import: Vital itself ignores settings it does not know. Load
    // everything this engine can represent and report what was left out,
    // instead of refusing the whole sound.
    importNotes_.clear();std::map<std::string,double> overrides;
    auto note=[&](const std::string& text){if(std::find(importNotes_.begin(),importNotes_.end(),text)==importNotes_.end())importNotes_.push_back(text);};
    auto controlValue=[&](const std::string& key,double value){
        auto forced=overrides.find(key);if(forced!=overrides.end())return forced->second;
        // 1.5 inserts Three Octaves at ID 5, shifting Power Chord..Odd Harmonics.
        // Internal IDs retain the 1.0 layout; new choices are appended at 11/12.
        if(modernStacks&&key.find("osc_")==0&&key.size()>12&&key.substr(key.size()-12)=="_stack_style"){
            if(value==5)return 11.0;if(value>=6&&value<=11)return value-1;
        }return value;
    };
    require(LoadSave::compareVersionStrings(version,"1.0.0")>=0,"Pre-1.0 Vital preset needs conversion in Vital");
    // Never silently clamp newer DSP modes to unrelated modes in this engine.
    for(auto i=s.begin();i!=s.end();++i)if(i.value().is_number()){
        const auto key=i.key();if(key=="polyphony"){require(number(i.value())>=1&&number(i.value())<=32,"Polyphony outside 1–32");continue;}if(key=="beats_per_minute")continue;
        // Compatibility metadata, not a new DSP control: newer presets store a
        // spectral phase that has no effect for morph modes 0–11. The unmodulated
        // default is accepted silently, any other value is ignored and reported.
        bool phaseDefault=false;
        for(int osc=1;osc<=3;++osc){auto prefix="osc_"+std::to_string(osc)+"_";
            if(key==prefix+"spectral_morph_phase"){phaseDefault=true;if(std::abs(number(i.value())-.5)>=1e-7)note("OSC "+std::to_string(osc)+" spectral phase ignored");}
            // Spectral modes added after Vital 1.0.6 do not exist in this engine:
            // the oscillator loads without spectral morphing (never another mode).
            if(key==prefix+"spectral_morph_type"&&number(i.value())>param(controlIndex(key)).max+1e-5){overrides[key]=0;note("OSC "+std::to_string(osc)+" spectral mode "+std::to_string(int(number(i.value())))+" not available, off");}
        }
        if(phaseDefault)continue;
        // 1.6 writes both ramp fields for every modulation slot. This older
        // engine has no added ramp stage: accept only the minimum setting as
        // a compatibility bypass, never a configured/modulated ramp. This is
        // not a claim of sample-identical 1.6 smoothing (see COMPATIBILITY.md).
        bool minimumRamp=false;
        for(int slot=1;slot<=64;++slot){auto prefix="modulation_"+std::to_string(slot)+"_ramp_";
            if(key==prefix+"up"||key==prefix+"down"){minimumRamp=true;if(number(i.value())!=-10.0)note("Modulation ramps ignored");}
        }
        if(minimumRamp)continue;
        int index=controlIndex(key);if(index<0){note("Ignored: "+key);continue;}
        double value=controlValue(key,number(i.value()));require(value>=param(index).min-1e-5&&value<=param(index).max+1e-5,"Unsupported preset value: "+key+" (Vital "+version+")");
    }
    require(!s.count("modulations")||s["modulations"].size()<=64,"More than 64 modulations");
    if(s.count("modulations"))for(const auto& route:s["modulations"]){std::string src=route.at("source"),dst=route.at("destination");
        if(!src.empty()&&std::find(sources_.begin(),sources_.end(),src)==sources_.end())note("Mod source skipped: "+src);
        if(!dst.empty()&&std::find(destinations_.begin(),destinations_.end(),dst)==destinations_.end())note("Mod target skipped: "+dst);
        if(route.count("line_mapping"))curve(route["line_mapping"]);}
    if(s.count("lfos")){require(s["lfos"].size()<=8,"Too many LFOs");for(const auto& l:s["lfos"])curve(l);}
    // jsonToState already renders. Prepare each changed table exactly once,
    // retaining the results until ALL preflight checks pass. Reuse unchanged
    // current tables; their canonical JSON describes the current engine data.
    std::array<std::unique_ptr<vital::Wavetable>,3> preparedTables;
    std::array<Json,3> preparedTableStates;
    if(s.count("wavetables")){
        require(s["wavetables"].size()==3,"Expected three wavetables");
        for(int o=0;o<3;++o){const auto& t=s["wavetables"][o];table(t);
            if(savedAssets_.count("wavetables")&&savedAssets_["wavetables"].size()==3&&savedAssets_["wavetables"][o]==t)continue;
            preparedTables[o]=std::make_unique<vital::Wavetable>(257);
            WavetableCreator c(preparedTables[o].get());c.jsonToState(t);preparedTableStates[o]=c.stateToJson();
        }
    }
    std::unique_ptr<SampleData> preparedSample;
    if(s.count("sample")&&!s["sample"].is_null())preparedSample=std::make_unique<SampleData>(sample(s["sample"]));
    // Preflight above must succeed before switching out of the legacy graph.
    clearRoutes();
    if(!s.count("wavetables"))defaultTables();
    // Do not build a fresh band-limited noise sample immediately before replacing
    // it with the preset's embedded sample. Missing samples still reset to noise.
    if(!s.count("sample")||s["sample"].is_null()){engine_->getSample()->init();savedAssets_.erase("sample");}
    for(int i=0;i<8;++i)engine_->getLfoSource(i)->initTriangle();
    programReset_.store(false);curveEdits_.store(0);
    for(const auto& b:bindings_)publish(b.index,s.count(b.key)?float(controlValue(b.key,s[b.key].get<double>())):param(b.index).def);
    // MPC budget: imported sounds start at 1x oversampling and at most eight
    // voices. Nearly every Vital preset stores 2x, which roughly doubles the
    // cost per voice. Both remain adjustable (HOME > VOICES); polyphony defaults
    // to three when absent and is written back when Auralis saves a .vital preset.
    publish(Voices,std::min(8.0f,s.value("polyphony",3.0f)));publish(controlIndex("oversampling"),0);publish(FullMode,1);
    for(int i=0;i<64;++i){publish(routes_[i].source,0);publish(routes_[i].destination,0);auto* mapping=engine_->getModulationBank().atIndex(i)->modulation_processor->lineMapGenerator();mapping->initLinear();
        if(s.count("modulations")&&size_t(i)<s["modulations"].size()){const auto& r=s["modulations"][i];std::string src=r["source"],dst=r["destination"];
            if(!src.empty()&&!dst.empty()&&std::find(sources_.begin(),sources_.end(),src)!=sources_.end()&&std::find(destinations_.begin(),destinations_.end(),dst)!=destinations_.end()){publish(routes_[i].source,float(std::find(sources_.begin(),sources_.end(),src)-sources_.begin()));publish(routes_[i].destination,float(std::find(destinations_.begin(),destinations_.end(),dst)-destinations_.begin()));}
            if(r.count("line_mapping"))loadCurve(mapping,r["line_mapping"]);}}
    for(int o=0;o<3;++o)if(preparedTables[o]){
        engine_->getWavetable(o)->adoptPrepared(*preparedTables[o]);
        savedAssets_["wavetables"][o]=std::move(preparedTableStates[o]);
    }
    if(preparedSample)loadSampleState(s["sample"],preparedSample.get());
    restoreAssets(s,false,false);
    savedAssets_["embedded_tables"]=ownTables;savedAssets_["embedded_sample"]=ownSample;
    savedAssets_["preset_name"]=preset.value("preset_name",std::string("Imported"));savedAssets_["author"]=preset.value("author",std::string());
    // Vital keeps a comment and a style beside preset_name (411 of the 425 shipped
    // presets name a style, 177 carry a comment). Carry both with the project, or
    // the first save writes the file back without its notes and its style.
    if(preset.count("comments"))savedAssets_["comments"]=preset.value("comments",std::string());else savedAssets_.erase("comments");
    if(preset.count("preset_style"))savedAssets_["preset_style"]=preset.value("preset_style",std::string());else savedAssets_.erase("preset_style");
    // Vital writes the renamed macros beside preset_name (macro1..macro4), not into
    // settings: read them here, on top of the defaults restoreAssets() just set.
    macroNamesSet_=false;
    for(int i=0;i<4;++i){
        const std::string key="macro"+std::to_string(i+1);
        if(preset.count(key)&&preset[key].is_string())macroNamesSet_=true;
    }
    for(int i=0;i<4;++i){
        const std::string key="macro"+std::to_string(i+1);
        macroNames_[size_t(i)]=preset.count(key)&&preset[key].is_string()?cleanMacroName(preset[key].get<std::string>(),i):"Macro "+std::to_string(i+1);
    }
    if(macroNamesSet_)savedAssets_["macro_names"]=Json(macroNames_);else savedAssets_.erase("macro_names");
    applyMacroNames();
    // A preset brings its own tables, sample and LFO shapes. A table selector names the
    // list file the preset's table came from, found by the wavetable's name; a preset
    // without its own tables plays the built-in waves, so it selects the built-in entry
    // (seen on the Live II: table 14 chosen, factory sound loaded, selector still said 14).
    selectPresetAssets(ownTables,ownSample,sourceLabel);
    publishList(lfoShapeSelect_,0);lastShape_=0;
}
inline void Vitaleon::loadSelections(){
    for(int o=0;o<3;++o){int selection=getInt(tableSelect_[o]);if(selection==lastTable_[o])continue;lastTable_[o]=selection;if(!selection)continue;
        Asset asset;{std::lock_guard<std::mutex> tables(tableMutex_);if(selection>=int(assets_[1].size()))continue;asset=assets_[1][size_t(selection)];}
        auto extension=std::filesystem::path(asset.entry.empty()?asset.path:asset.entry).extension().string();for(auto& c:extension)c=char(std::tolower((unsigned char)c));if(extension==".wav"){
            dsp::WavData w;vitaleon_assets::require(dsp::parseWav(readAssetBytes(asset),w)&&w.numFrames()<=16777216,"Invalid wavetable WAV");
            WavetableCreator c(engine_->getWavetable(o));c.initFromAudioFile(w.channels[0].data(),int(w.numFrames()),int(w.sampleRate),WavetableCreator::kWavetableSplice,FileSource::kNoInterpolate);c.render();auto tableState=c.stateToJson();tableState["name"]=asset.name;savedAssets_["wavetables"][o]=std::move(tableState);
        }else{loadTable(o,readAsset(asset));savedAssets_["wavetables"][o]["name"]=asset.name;}
    }
    int sampleIndex=getInt(sampleSelect_);if(sampleIndex!=lastSample_){lastSample_=sampleIndex;if(sampleIndex){const auto& asset=assets_[2].at(sampleIndex);dsp::WavData w;
        vitaleon_assets::require(dsp::parseWav(readAssetBytes(asset),w)&&w.numFrames()>=4&&w.numFrames()<=16777216,"Invalid sample WAV");
        Json data={{"name",asset.name},{"length",w.numFrames()},{"sample_rate",int(w.sampleRate)}};
        for(int ch=0;ch<std::min(2,w.numChannels());++ch){std::vector<int16_t> pcm(w.numFrames());for(size_t i=0;i<pcm.size();++i){vitaleon_assets::require(std::isfinite(w.channels[ch][i]),"Non-finite WAV");pcm[i]=int16_t(std::round(mpc::clamp(w.channels[ch][i],-1.0f,1.0f)*32767));}data[ch?"samples_stereo":"samples"]=Base64::toBase64(pcm.data(),pcm.size()*2).toStdString();}loadSampleState(data);}
        // A preset load, a project restore and the picker all land here: keep the
        // list's cursor and its accent on the sample that is now loaded.
        showSampleCursor(sampleIndex);publishSampleList();}
    int shape=getInt(lfoShapeSelect_);if(shape!=lastShape_){lastShape_=shape;if(shape){loadCurve(engine_->getLfoSource(getInt(lfoSelect_)-1),readAsset(assets_[3].at(shape)));curveSelectionChanged_.store(true);}}
}
inline void Vitaleon::editLfo(){
    auto* curve=selectedCurve();
    unsigned edits=curveEdits_.exchange(0);
    if(edits){
        switch((edits&1)?getInt(lfoShape_):0){case 1:curve->initTriangle();break;case 2:curve->initSin();break;case 3:curve->initSawUp();break;case 4:curve->initSawDown();break;case 5:curve->initSquare();break;default:{
            int n=(edits&2)?getInt(pointCount_):curve->getNumPoints();if(n!=curve->getNumPoints()){while(curve->getNumPoints()<n)curve->addMiddlePoint(curve->getNumPoints()-2);while(curve->getNumPoints()>n)curve->removePoint(curve->getNumPoints()-2);}
            int p=mpc::clamp(getInt(pointSelect_)-1,0,n-1);float lo=p?curve->getPoint(p-1).first:0,hi=p+1<n?curve->getPoint(p+1).first:1;
            auto point=curve->getPoint(p);if(edits&4)point.first=mpc::clamp(get(pointX_),lo,hi);if(edits&8)point.second=1-get(pointY_);
            curve->setPoint(p,point);if(edits&16)curve->setPower(p,get(pointCurve_));break;}}
        if(edits&32)curve->setSmooth(getBool(lfoSmooth_));curve->render();publish(lfoShape_,0);
    }
    curveSelectionChanged_.store(false);refreshCurveControls();
}
inline void Vitaleon::refreshCurveControls(){
    const auto* curve=selectedCurve();int p=mpc::clamp(getInt(pointSelect_)-1,0,curve->getNumPoints()-1);
    auto edits=curveEdits_.load();publish(pointSelect_,float(p+1));
    if(!(edits&2))publish(pointCount_,float(curve->getNumPoints()));
    if(!(edits&4))publish(pointX_,curve->getPoint(p).first);
    if(!(edits&8))publish(pointY_,1-curve->getPoint(p).second);
    if(!(edits&16))publish(pointCurve_,curve->getPower(p));
    if(!(edits&32))publish(lfoSmooth_,curve->smooth()?1:0);
}

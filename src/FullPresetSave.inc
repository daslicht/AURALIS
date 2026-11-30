// SPDX-License-Identifier: GPL-3.0-or-later
// Writing a .vital preset: the inverse of loadPreset() in FullAssets.inc. Every control
// value is read back from its parameter, so the file describes exactly what sounds; only
// the parts no parameter carries come from savedAssets_ (three tables, the sample, the
// eight LFO shapes and the 64 mapping curves).
inline std::string Vitaleon::vitalPresetFolder(){return mpc::contentPath("Presets/User");}
inline std::string Vitaleon::vitalPresetFileName(const std::string& loaded,const std::string& folder){
    // Neither the MPC nor the Force hands a plugin a text field, so the name comes from
    // the sound that is loaded. An existing file is never replaced: the next free number
    // is used, which makes SAVE safe on the factory sounds.
    std::string cleaned;
    bool space=false;
    for(unsigned char c:loaded){
        const bool drop=c<32||c==127||c=='/'||c=='\\'||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|';
        if(drop||c==' '){space=!cleaned.empty();continue;}
        if(space){cleaned+=' ';space=false;}
        cleaned+=char(c);
    }
    while(!cleaned.empty()&&(cleaned.back()=='.'||cleaned.back()==' '))cleaned.pop_back();
    if(cleaned.empty())cleaned="Preset";
    // 60 bytes keep the whole path short; a cut must not split a UTF-8 character.
    constexpr size_t kMaxBytes=60;
    if(cleaned.size()>kMaxBytes){size_t end=kMaxBytes;while(end>0&&(uint8_t(cleaned[end])&0xc0)==0x80)--end;cleaned.resize(end);}
    for(int copy=1;copy<1000;++copy){
        const std::string name=copy==1?cleaned+".vital":cleaned+" "+std::to_string(copy)+".vital";
        std::error_code ec;
        if(!std::filesystem::exists(folder+"/"+name,ec))return name;
    }
    return std::string();
}
inline Vitaleon::Json Vitaleon::buildVitalPreset(const std::string& name){
    // Fresh curves and a fresh sample, exactly as a project save sees them.
    captureAssets();
    Json settings=Json::object();
    for(const auto& binding:bindings_)settings[binding.key]=get(binding.index);
    // The tempo is a global engine setting, not a control of the sound.
    const auto controls=engine_->getControls();
    const auto tempo=controls.find("beats_per_minute");
    if(tempo!=controls.end())settings["beats_per_minute"]=tempo->second->value();
    Json modulations=Json::array();
    for(int i=0;i<64;++i){
        const Route& route=routes_[i];
        if(!route.connected)continue;
        const int source=getInt(route.source),destination=getInt(route.destination);
        if(source<=0||destination<=0)continue;
        Json entry={{"source",sources_.at(size_t(source))},{"destination",destinations_.at(size_t(destination))}};
        // The amount and its three switches are ordinary controls in this project, so a
        // reader that keeps them there and one that keeps them in the route both match.
        const std::string prefix="modulation_"+std::to_string(i+1)+"_";
        for(const char* field:{"amount","bipolar","stereo","bypass"}){
            const auto found=indices_.find(prefix+field);
            if(found!=indices_.end())entry[field]=get(found->second);
        }
        if(savedAssets_.count("line_mappings")&&savedAssets_["line_mappings"].size()>size_t(i))
            entry["line_mapping"]=savedAssets_["line_mappings"][size_t(i)];
        modulations.push_back(std::move(entry));
    }
    settings["modulations"]=std::move(modulations);
    for(const char* key:{"wavetables","lfos","sample"})
        if(savedAssets_.count(key))settings[key]=savedAssets_[key];
    std::string author;
    const auto authorEntry=savedAssets_.find("author");
    if(authorEntry!=savedAssets_.end()&&authorEntry->is_string())author=authorEntry->get<std::string>();
    // 1.0.6 is the version of the engine port and the numbering this project stores:
    // newer unison stack types are translated on import, never written back.
    return Json{{"synth_version",ProjectInfo::versionString},{"preset_name",name},
        {"author",author},{"comments",std::string()},{"settings",std::move(settings)}};
}
inline void Vitaleon::saveVitalPreset(){saveVitalPreset(vitalPresetFolder());}
inline void Vitaleon::saveVitalPreset(const std::string& folder){
    std::string loaded;
    {std::lock_guard<std::mutex> lock(stateMutex_);loaded=loadedName_;}
    std::error_code ec;
    std::filesystem::create_directories(folder,ec);
    if(ec){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Save failed: cannot create Content/Presets/User.";}
        setLoadStatus(2);return;
    }
    const std::string name=vitalPresetFileName(loaded,folder);
    if(name.empty()){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Save failed: too many copies of this name.";}
        setLoadStatus(2);return;
    }
    std::string text;
    try{
        std::lock_guard<std::mutex> lock(stateMutex_);
        text=buildVitalPreset(loaded).dump();
    }catch(const std::exception& e){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_=std::string("Save failed: ")+e.what();}
        setLoadStatus(2);return;
    }
    // Temp file and rename, like Favourites.json: a power cut leaves no half-written preset.
    const std::string path=folder+"/"+name,temp=path+".tmp";
    std::FILE* file=std::fopen(temp.c_str(),"wb");
    if(file==nullptr){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Save failed: cannot write "+name+".";}
        setLoadStatus(2);return;
    }
    const bool written=std::fwrite(text.data(),1,text.size(),file)==text.size();
    std::fclose(file);
    if(!written||std::rename(temp.c_str(),path.c_str())!=0){
        std::remove(temp.c_str());
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Save failed: "+name+" was not written.";}
        setLoadStatus(2);return;
    }
    {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Saved: User/"+name;}
    setLoadStatus(0);
    // Only the listing that already shows this folder is refreshed: a save must not move
    // the list the user is working in, the status line names the file instead.
    {std::lock_guard<std::mutex> lock(browserMutex_);
     if(!browser_.path.empty()&&browser_.path==folder&&browserJobs_.size()<16){
        BrowserJob job{12,folder,browser_.root};
        browserJobs_.push_back(std::move(job));browserPending_.fetch_add(1);
     }}
}
inline void Vitaleon::servicePresetSave(){
    // The tap only records the request; the service thread owns the disk, like the
    // favourites file and the learned notes.
    if(!presetSavePending_.exchange(false,std::memory_order_relaxed))return;
    saveVitalPreset();
}

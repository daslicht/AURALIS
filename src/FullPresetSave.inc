// SPDX-License-Identifier: GPL-3.0-or-later
// Writing a .vital preset: the inverse of loadPreset() in FullAssets.inc. Every control
// value is read back from its parameter, so the file describes exactly what sounds; only
// the parts no parameter carries come from savedAssets_ (three tables, the sample, the
// eight LFO shapes and the 64 mapping curves).
inline std::string Vitaleon::vitalPresetFileName(const std::string& loaded){
    // Neither the MPC nor the Force hands a plugin a text field, so the name comes from
    // the sound that is loaded. This name is only used when the sound has no source file.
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
    return cleaned+".vital";
}
inline Vitaleon::Json Vitaleon::buildVitalPreset(const std::string& name){
    // Fresh curves and a fresh sample, exactly as a project save sees them.
    captureAssets();
    Json settings=Json::object();
    for(const auto& binding:bindings_)settings[binding.key]=get(binding.index);
    settings["polyphony"]=getInt(Voices);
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
    auto savedString=[this](const char* key){std::string value;const auto found=savedAssets_.find(key);
        if(found!=savedAssets_.end()&&found->is_string())value=found->get<std::string>();return value;};
    const std::string author=savedString("author");
    // 1.0.6 is the version of the engine port and the numbering this project stores:
    // newer unison stack types are translated on import, never written back.
    // The comment and the style are the preset's own, read on load: writing an empty
    // comment here erased the author's notes on the first save.
    Json data={{"synth_version",ProjectInfo::versionString},{"preset_name",name},
        {"author",author},{"comments",savedString("comments")},
        {"preset_style",savedString("preset_style")},{"settings",std::move(settings)}};
    // Vital keeps the renamed macros beside the preset name, so a file saved here opens
    // in Vital Desktop with the same four names it shows on the Force.
    for(int i=0;i<4;++i)data["macro"+std::to_string(i+1)]=macroNames_[size_t(i)];
    return data;
}
inline void Vitaleon::saveVitalPreset(){
    std::string loaded;Asset source;
    {std::lock_guard<std::mutex> lock(stateMutex_);loaded=loadedName_;source=selectedAsset_;}
    if(source.path.empty()){
        // Built-in or project-embedded sounds have no original disk file to replace.
        saveVitalPreset(mpc::contentPath("Presets/User"));return;
    }
    if(!source.entry.empty()){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Save failed: a preset inside a bank cannot be replaced.";}
        setLoadStatus(2);return;
    }
    std::filesystem::path path(source.path);std::string extension=path.extension().string();
    for(auto& c:extension)c=char(std::tolower((unsigned char)c));
    std::error_code ec;
    if(extension!=".vital"||!std::filesystem::is_regular_file(path,ec)||ec){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Save failed: the loaded sound's source .vital file is unavailable.";}
        setLoadStatus(2);return;
    }
    // The Directory line already names the folder, and the status line is four parts of 28
    // characters: a deep path pushed the file name out of the first part the page shows, so
    // the confirmation names only the file it wrote.
    writeVitalPreset(path.string(),loaded,path.filename().string());
}
inline void Vitaleon::saveVitalPreset(const std::string& folder){
    std::string loaded;{std::lock_guard<std::mutex> lock(stateMutex_);loaded=loadedName_;}
    std::error_code ec;
    std::filesystem::create_directories(folder,ec);
    if(ec){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Save failed: cannot create Content/Presets/User.";}
        setLoadStatus(2);return;
    }
    const std::string name=vitalPresetFileName(loaded);
    writeVitalPreset(folder+"/"+name,loaded,"User/"+name);
}
// The whole status line is four parts of 28 characters, and the page suffix sits behind it:
// a long file name keeps its head and its extension, elided in the middle like a row label.
inline std::string presetStatusName(const std::string& name){
    constexpr size_t kMax=48,kHead=30,kTail=15;
    if(name.size()<=kMax)return name;
    size_t head=kHead,tail=name.size()-kTail;
    while(head>0&&(uint8_t(name[head])&0xc0)==0x80)--head;
    while(tail<name.size()&&(uint8_t(name[tail])&0xc0)==0x80)++tail;
    return name.substr(0,head)+"..."+name.substr(tail);
}
inline void Vitaleon::writeVitalPreset(const std::string& path,const std::string& loaded,const std::string& displayTarget){
    const std::string name=std::filesystem::path(path).filename().string();
    std::string text;
    try{
        std::lock_guard<std::mutex> lock(stateMutex_);
        text=buildVitalPreset(loaded).dump();
    }catch(const std::exception& e){
        {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_=std::string("Save failed: ")+e.what();}
        setLoadStatus(2);return;
    }
    // Temp file and rename, like Favourites.json: a power cut leaves no half-written preset.
    const std::string temp=path+".tmp";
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
    {std::lock_guard<std::mutex> lock(stateMutex_);loadMessage_="Saved: "+presetStatusName(displayTarget);}
    setLoadStatus(0);
    // Only the listing that already shows this folder is revealed again, so the saved file
    // is the row the frame stands on: a save must not move the list the user is working in.
    // The job keeps the message above; a plain re-list used to replace it with the folder
    // hint, which read like a failed save (user report).
    {std::lock_guard<std::mutex> lock(browserMutex_);
     const std::string folder=std::filesystem::path(path).parent_path().string();
     if(!browser_.path.empty()&&browser_.path==folder&&browserJobs_.size()<16){
        BrowserJob job{16,path,browser_.root};
        job.keepStatus=true;
        browserJobs_.push_back(std::move(job));browserPending_.fetch_add(1);
     }}
}
inline void Vitaleon::servicePresetSave(){
    // The tap only records the request; the service thread owns the disk, like the
    // favourites file and the learned notes.
    if(!presetSavePending_.exchange(false,std::memory_order_relaxed))return;
    // The button lights at the tap, not after the disk work: a sample-heavy preset takes long
    // enough that the press would otherwise look dead (user request: feedback like INIT).
    flashSavePress();
    saveVitalPreset();
    // A slow write blocks this loop, so start the visible flash again once the file is
    // written: the lit look is never spent on the disk work.
    saveFlashDue_.store(nowMs()+kRandomFlashMs,std::memory_order_relaxed);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Table picker (0.3.35, user request). The wavetable list comes from the Content
// folder at run time, so its names can never be generated labels: the view fills
// readouts and the rows are buttons. The data wheel turns Table Cursor and the
// entry is loaded once the wheel rests, so a fast spin parses only the table it
// lands on. The list itself reads that same cursor, so nothing can lag behind.
inline std::string Vitaleon::tableText(const std::string& text,size_t limit){
    size_t end=std::min(text.size(),limit);
    while(end>0&&end<text.size()&&(uint8_t(text[end])&0xc0)==0x80)--end;
    return text.substr(0,end);
}
inline int Vitaleon::tableCount(){std::lock_guard<std::mutex> tables(tableMutex_);return int(assets_[1].size());}
inline int Vitaleon::tablePageCount(){return std::max(1,(tableCount()+kTableRows-1)/kTableRows);}
inline std::string Vitaleon::tableFolder(const Asset& asset){
    if(!asset.entry.empty()){
        // A bank row: keep the bank name and the folders inside the bank, without the
        // type folder that names the kind. "Factory/Wavetables/Basic/Classic Blend"
        // reads "FactoryContent/Factory/Basic" instead of a cut-off prefix.
        std::vector<std::string> parts;
        for(auto folder=std::filesystem::path(asset.entry).parent_path();!folder.empty()&&folder!=folder.parent_path();folder=folder.parent_path()){
            std::string part=folder.filename().string(),folded=part;lowerText(folded);
            if(folded=="wavetables"||folded=="samples"||folded=="lfos")continue;
            parts.insert(parts.begin(),std::move(part));
        }
        std::string folder=asset.bank;
        for(const auto& part:parts)folder+="/"+part;
        return tableText(folder,28);
    }
    const size_t slash=asset.label.find_last_of('/');
    if(slash==std::string::npos)return tableText(asset.bank,28);
    std::string folder=asset.label.substr(0,slash);
    while(!folder.empty()&&folder.back()==' ')folder.pop_back();
    return tableText(folder,28);
}
inline void Vitaleon::createTables(){
    auto integer=[&](const char* id,const char* name,int max){auto p=mpc::intParam(id,name,0,std::max(1,max),0);p.automatable=false;return addParam(p);};
    tableViewTarget_=integer("table_view_target","Table Oscillator",2);
    // Kept as a parameter instead of a member: it is already saved in projects
    // and automated by hosts. Deleting it would shift the index of every
    // parameter after it and silently retarget old automation.
    tableViewPage_=integer("table_view_page","Table Page",511);
    // Legacy slot: the knob wrote this 0..1 cursor before the step handle existed. It
    // stays so no later parameter index moves; nothing reads or writes it any more.
    {auto p=mpc::floatParam("table_view_cursor","Table Cursor",0,1,0);p.automatable=false;addParam(p);}

    tableOpen_=numParams();
    for(int i=0;i<3;++i){auto p=mpc::boolParam(("table_open_"+std::to_string(i+1)).c_str(),("Open Osc "+std::to_string(i+1)+" Table").c_str(),false);p.automatable=false;addParam(p);}
    const char* commands[]={"Table Previous Page","Table Next Page","Table Reload","Table Built-in"};
    tableCommands_=numParams();
    for(int i=0;i<4;++i){auto p=mpc::boolParam(("table_command_"+std::to_string(i)).c_str(),commands[i],false);p.automatable=false;addParam(p);}
    tableRows_=numParams();
    for(int i=0;i<kTableRows;++i){auto p=mpc::boolParam(("table_row_"+std::to_string(i)).c_str(),("Select Table Row "+std::to_string(i+1)).c_str(),false);p.automatable=false;addParam(p);}
    tableRowStates_=numParams();for(int i=0;i<kTableRows;++i)addReadout("table_row_"+std::to_string(i)+"_state");
    tableRowNames_=numParams();for(int i=0;i<kTableRows;++i)addReadout("table_row_"+std::to_string(i)+"_name");
    tableRowFolders_=numParams();for(int i=0;i<kTableRows;++i)addReadout("table_row_"+std::to_string(i)+"_folder");
    tablePosition_=addReadout("table_position");
    tableStatus_=numParams();for(int i=0;i<2;++i)addReadout("table_status_"+std::to_string(i));
    tableNameReadout_=numParams();for(int i=0;i<3;++i)addReadout("display_table_name_"+std::to_string(i+1));
    tableCursor_=0;
}
inline void Vitaleon::publishTables(){
    if(tableRowStates_<0)return;
    const int count=tableCount();
    const int pages=tablePageCount();
    const int cursor=mpc::clamp(tableCursor_,0,std::max(0,count-1));
    const int page=mpc::clamp(getInt(tableViewPage_),0,pages-1);
    // A fresh value in every readout makes the host ask for its text again.
    static std::atomic<unsigned> serial{0};
    const float marker=float((++serial)%16000000)/16000000;
    for(int p=tableRowStates_;p<numParams()&&p<tableNameReadout_+3;++p)publishNormalised(p,marker);
    for(int row=0;row<kTableRows;++row){
        const int at=page*kTableRows+row;
        if(at>=count){publishNormalised(tableRowStates_+row,0);continue;}
        publishNormalised(tableRowStates_+row,at==cursor?1.0f:0.5f);
    }
    for(int o=0;o<3;++o){
        const int selected=mpc::clamp(getInt(tableSelect_[o]),0,std::max(0,count-1));
        publishNormalised(tableNameReadout_+o,float(selected+1)/float(std::max(1,count)));
    }
}
// Appended after every other parameter, so no existing slot index moves.
inline void Vitaleon::createTableStep(){
    // 0.3.37: the wheel control. A plain parameter is turned by 1/100 of its range
    // per click and its own steps are ignored, so a fraction of the cursor had to be
    // turned back into an entry after every click and the host kept its own position.
    // The skin gives this one kTableSteps replacementStrings: the value is the entry,
    // one click is exactly one table and the knob cannot drift against the list.
    auto s=mpc::intParam("table_view_step","Table Step",0,kTableSteps-1,0);s.automatable=false;tableViewStep_=addParam(s);
}
inline int Vitaleon::drawRandomTable(){
    std::lock_guard<std::mutex> tables(tableMutex_);
    const int count=int(assets_[1].size());
    if(count<=1)return -1; // index 0 is the built-in/current table
    std::lock_guard<std::mutex> random(randomDeckMutex_);
    std::uniform_int_distribution<int> pick(1,count-1);
    return pick(randomRng_);
}
inline void Vitaleon::serviceTableRandomFlash(){
    if(tableRandomFlash_<0||!tableRandomFlashDue_.load(std::memory_order_relaxed))return;
    if(requested_.load(std::memory_order_relaxed)!=completed_.load(std::memory_order_relaxed)){
        tableRandomFlashDue_.store(nowMs()+kRandomFlashMs,std::memory_order_relaxed);return;
    }
    servicePressFlash(tableRandomFlash_,tableRandomFlashDue_);
}
// Every cursor control — the step knob, a row button, BUILT-IN, a loaded project —
// lands here: the step handle and the page follow the entry.
inline void Vitaleon::showTableCursor(int entry){
    if(tableRowStates_<0)return;
    tableCursor_=mpc::clamp(entry,0,std::max(0,tableCount()-1));
    if(tableViewStep_>=0)publish(tableViewStep_,float(mpc::clamp(tableCursor_,0,kTableSteps-1)));
    if(tableViewPage_>=0)publish(tableViewPage_,float(tableCursor_/kTableRows));
}
// 0.3.56 (user request): a loaded preset selects the table file it uses in the picker
// list. Vital keeps a wavetable inside the preset and stores no path, but the wavetable
// carries its name and a .vitaltable file is named after it, so the entry with that file
// name is the preset's table. The entry inside the loaded preset's own pack wins over a
// same-named file elsewhere; the exact name beats one that differs only in case. 0 means
// no file matches: the built-in entry stays selected.
inline int Vitaleon::presetTableEntry(const Json& table,const std::string& pack){
    if(!table.is_object())return 0;
    const auto name=table.find("name");
    if(name==table.end()||!name->is_string())return 0;
    const std::string wanted=name->get<std::string>();
    if(wanted.empty())return 0;
    std::string foldedWanted=wanted;lowerText(foldedWanted);
    std::lock_guard<std::mutex> lock(tableMutex_);
    int firstExact=0,firstFolded=0,packExact=0,packFolded=0;
    for(size_t i=1;i<assets_[1].size();++i){
        const Asset& asset=assets_[1][i];
        const bool exact=asset.name==wanted;
        std::string file=asset.name;lowerText(file);
        const bool folded=file==foldedWanted;
        if(!exact&&!folded)continue;
        const bool own=!pack.empty()&&asset.label.compare(0,pack.size(),pack)==0;
        if(!firstExact&&exact)firstExact=int(i);
        if(!firstFolded&&folded)firstFolded=int(i);
        if(!packExact&&exact&&own)packExact=int(i);
        if(!packFolded&&folded&&own)packFolded=int(i);
    }
    return packExact?packExact:firstExact?firstExact:packFolded?packFolded:firstFolded;
}
inline int Vitaleon::presetSampleEntry(const Json& sample,const std::string& pack){
    if(!sample.is_object())return 0;
    const auto name=sample.find("name");
    if(name==sample.end()||!name->is_string())return 0;
    const std::string wanted=name->get<std::string>();
    if(wanted.empty())return 0;
    std::string foldedWanted=wanted;lowerText(foldedWanted);
    int firstExact=0,firstFolded=0,packExact=0,packFolded=0;
    for(size_t i=1;i<assets_[2].size();++i){
        const Asset& asset=assets_[2][i];
        const bool exact=asset.name==wanted;
        std::string file=asset.name;lowerText(file);
        const bool folded=file==foldedWanted;
        if(!exact&&!folded)continue;
        const bool own=!pack.empty()&&asset.label.compare(0,pack.size(),pack)==0;
        if(!firstExact&&exact)firstExact=int(i);
        if(!firstFolded&&folded)firstFolded=int(i);
        if(!packExact&&exact&&own)packExact=int(i);
        if(!packFolded&&folded&&own)packFolded=int(i);
    }
    return packExact?packExact:firstExact?firstExact:packFolded?packFolded:firstFolded;
}
inline void Vitaleon::selectPresetAssets(bool ownTables,bool ownSample,const std::string& sourceLabel){
    std::array<int,3> matches{{0,0,0}};
    // A label is "Pack/..." for a loose preset and "Bank / entry" for a bank preset;
    // the text up to the first slash is the same prefix a table or sample of that pack
    // carries.
    std::string pack;
    const size_t slash=sourceLabel.find('/');
    if(slash!=std::string::npos)pack=sourceLabel.substr(0,slash+1);
    if(ownTables){
        const auto state=savedAssets_.find("wavetables");
        if(state!=savedAssets_.end()&&state->is_array())
            for(size_t o=0;o<state->size()&&o<3;++o)matches[o]=presetTableEntry(state->at(o),pack);
    }
    // The list shows one cursor for all oscillators: the picker's target oscillator wins,
    // otherwise the first oscillator whose table has a file.
    const int target=tableViewTarget_>=0?mpc::clamp(getInt(tableViewTarget_),0,2):0;
    int cursor=matches[size_t(target)];
    if(!cursor)for(int o=0;o<3;++o)if(matches[size_t(o)]){cursor=matches[size_t(o)];break;}
    for(int o=0;o<3;++o){publishList(tableSelect_[o],float(matches[size_t(o)]));lastTable_[o]=matches[size_t(o)];}
    showTableCursor(cursor);
    publishTables();
    // The sample gets the same file match as the tables. When no file matches, entry 0
    // stays selected and the picker prints the embedded sample's own name (user report:
    // bank presets looked as if their sample and tables were not found).
    int sampleMatch=0;
    if(ownSample){
        const auto state=savedAssets_.find("sample");
        if(state!=savedAssets_.end())sampleMatch=presetSampleEntry(*state,pack);
    }
    publishList(sampleSelect_,float(sampleMatch));lastSample_=sampleMatch;
    showSampleCursor(sampleMatch);publishSampleList();
}
inline void Vitaleon::tableReload(){
    // Content may have gained files: a loose table, a new subfolder, or the Wavetables
    // folder of a preset pack. Tables inside a bank are read again too, because a bank
    // entry can only change by re-reading the bank. The list is built before the lock is
    // taken, so a disk walk never holds up a reader of the live list.
    std::array<std::vector<Asset>,4> files;
    scanContent(files,1);
    const std::string warning=scanBanks(files,1);
    std::vector<Asset> list;
    list.reserve(files[1].size()+1);
    list.push_back({"Built-in / current","","","Built-in / current",""});
    list.insert(list.end(),files[1].begin(),files[1].end());
    finishAssets(list,"Loose tables");
    {std::lock_guard<std::mutex> tables(tableMutex_);assets_[1].swap(list);}
    for(int o=0;o<3;++o){
        const int last=std::max(0,tableCount()-1);
        if(getInt(tableSelect_[o])>last)publishList(tableSelect_[o],float(last));
    }
    // A reload can drop the entry the cursor points at.
    showTableCursor(tableCursor_);
    {std::lock_guard<std::mutex> state(stateMutex_);loadMessage_=warning.empty()?"Tables: "+std::to_string(tableCount()):warning;}
}
inline bool Vitaleon::tableChanged(int index,float plain){
    (void)plain;
    if(tableOpen_<0)return false;
    if(index>=tableOpen_&&index<tableOpen_+3){
        publish(index,0);
        const int o=index-tableOpen_;
        const int count=std::max(1,tableCount());
        const int selected=mpc::clamp(getInt(tableSelect_[o]),0,count-1);
        publish(tableViewTarget_,float(o));
        showTableCursor(selected);
        // 0.3.36: the list is the oscillator page's seventh section, not a page.
        navigateTo(groupMemberPage(1,o),0);
        publishTables();browserDisplayDirty_.store(true);return true;
    }
    // The discrete knob: its value is the entry, so no fraction has to be decoded.
    if(index==tableViewStep_){
        showTableCursor(getInt(tableViewStep_));
        // 0.3.43 (user request): the wheel is the loader. Every entry it lands on loads
        // at once, through the same path as tapping its row, so no second press and no
        // load button are needed. loadSelections() always applies the selection that is
        // current when the service thread runs, so a fast spin coalesces to the tables
        // it actually passes instead of stopping at the last one.
        const int slot=mpc::clamp(getInt(tableViewTarget_),0,2);
        if(tableCount()>0)publishList(tableSelect_[slot],float(tableCursor_));
        requestService(false);
        publishTables();browserDisplayDirty_.store(true);return true;
    }
    if(index==tableRandom_){
        if(plain<=0)return true;
        publish(index,0);flashPress(tableRandomFlash_,tableRandomFlashDue_);
        const int entry=drawRandomTable();
        if(entry<0){
            {std::lock_guard<std::mutex> state(stateMutex_);loadMessage_="No external wavetables.";}
            setLoadStatus(2);return true;
        }
        const int slot=mpc::clamp(getInt(tableViewTarget_),0,2);
        showTableCursor(entry);publishList(tableSelect_[slot],float(entry));
        requestService(false);publishTables();browserDisplayDirty_.store(true);return true;
    }
    if(index>=tableCommands_&&index<tableCommands_+4){
        publish(index,0);
        const int command=index-tableCommands_;
        const int pages=tablePageCount();
        if(command==0||command==1)publish(tableViewPage_,float(mpc::clamp(getInt(tableViewPage_)+(command?1:-1),0,pages-1)));
        else if(command==2)tableReload();
        else{
            // Built-in: index 0 is the built-in table, at once.
            const int slot=mpc::clamp(getInt(tableViewTarget_),0,2);
            showTableCursor(0);publishList(tableSelect_[slot],0);
            requestService(false);
        }
        publishTables();browserDisplayDirty_.store(true);return true;
    }
    if(index>=tableRows_&&index<tableRows_+kTableRows){
        publish(index,0);
        const int slot=mpc::clamp(getInt(tableViewTarget_),0,2);
        const int page=mpc::clamp(getInt(tableViewPage_),0,tablePageCount()-1);
        const int at=page*kTableRows+(index-tableRows_);
        if(at<tableCount()){
            showTableCursor(at);
            publishList(tableSelect_[slot],float(at));
            requestService(false);
        }
        publishTables();browserDisplayDirty_.store(true);return true;
    }
    return false;
}
inline bool Vitaleon::formatTable(int index,std::string& out){
    if(tableRowStates_<0)return false;
    const int count=tableCount();
    const int pages=tablePageCount();
    const int page=mpc::clamp(getInt(tableViewPage_),0,pages-1);
    if(index>=tableRowStates_&&index<tableRowStates_+kTableRows){
        const int at=page*kTableRows+(index-tableRowStates_);
        out=at<count&&at==mpc::clamp(tableCursor_,0,std::max(0,count-1))?">":"";
        return true;
    }
    if(index>=tableRowNames_&&index<tableRowNames_+kTableRows){
        const int at=page*kTableRows+(index-tableRowNames_);
        if(at<count){
            if(at==0){
                // Row 0 is the sound's current table: name the embedded preset table
                // it holds instead of a generic label that looks like a missing file.
                const int target=tableViewTarget_>=0?mpc::clamp(getInt(tableViewTarget_),0,2):0;
                const std::string current=currentTableName(target);
                if(!current.empty()){out=tableText("Current: "+current,31);return true;}
            }
            std::lock_guard<std::mutex> tables(tableMutex_);const auto& asset=assets_[1][size_t(at)];out=tableText(asset.name,31);
        }
        return true;
    }
    if(index>=tableRowFolders_&&index<tableRowFolders_+kTableRows){
        const int at=page*kTableRows+(index-tableRowFolders_);
        if(at<count){std::lock_guard<std::mutex> tables(tableMutex_);out=tableFolder(assets_[1][size_t(at)]);}
        return true;
    }
    if(index==tableViewStep_){
        // 0.3.34 (user request): the table tile shows the position in the list, not the
        // raw step label, so the skin's ValueSlider reads '12/33'.
        const int count=std::max(1,tableCount());
        out=std::to_string(mpc::clamp(tableCursor_,0,count-1)+1)+"/"+std::to_string(count);
        return true;
    }
    if(index==tablePosition_){
        out="Page "+std::to_string(page+1)+"/"+std::to_string(pages);
        if(count>0)out+="  "+std::to_string(mpc::clamp(tableCursor_,0,count-1)+1)+"/"+std::to_string(count);
        return true;
    }
    if(index>=tableStatus_&&index<tableStatus_+2){
        std::lock_guard<std::mutex> state(stateMutex_);
        const std::string message=pendingPreset_.load()>=0?"Load requested...":loadMessage_;
        size_t start=0,end=0;
        for(int part=0;part<=index-tableStatus_;++part){
            start=end;end=std::min(message.size(),start+31);
            while(end>start&&end<message.size()&&(uint8_t(message[end])&0xc0)==0x80)--end;
            if(end<message.size()){size_t space=message.rfind(' ',end-1);if(space!=std::string::npos&&space>start+14)end=space+1;}
        }
        out=message.substr(start,end-start);return true;
    }
    if(index>=tableNameReadout_&&index<tableNameReadout_+3){
        const int o=index-tableNameReadout_;
        const int selected=mpc::clamp(getInt(tableSelect_[o]),0,std::max(0,count-1));
        if(count>0&&selected>0){std::lock_guard<std::mutex> tables(tableMutex_);out=tableText(assets_[1][size_t(selected)].name,31);}
        else{
            const std::string current=currentTableName(o);
            out=current.empty()?"Built-in / current":tableText(current,31);
        }
        return true;
    }
    return false;
}

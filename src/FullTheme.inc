// SPDX-License-Identifier: GPL-3.0-or-later
// 0.3.55 (user request): the APPEARANCE page switches between the shipped
// skins. A skin is a host document that is read when the plugin loads; its format
// has no theme switch, so nothing can repaint a running screen. The choice is
// therefore stored in Skin.json next to the plugin and the matching variant is
// copied over the active skin files at the next load. Only the constructor and the
// service thread touch these files, never the audio thread.
// 0.0.49 (user request): a third, plain skin draws generic host controls only and
// names no images, so it ships its own Q-Link map beside the active one. Every
// theme swap therefore copies the TUI and Q-Link files together.
#include <cctype>
#include <cstdio>
#include <system_error>

// The host picks the skin file that matches its product: an Akai Force reads
// "TUI - Force.json", an MPC reads "TUI.json", and one plugin folder is copied to
// either device. The plugin cannot see which of the two its host drew, so the
// choice is written to both; the copy for the other product is one file nobody
// reads. Deciding this at compile time does not work: the deployed build defines no
// product macro, so a version that wrote only "TUI.json" left the Force on the
// theme it shipped with however often the plugin was reloaded (user report).
struct SkinFile{std::string variant,active,qvariant,qactive;};
inline std::string themeCaption(const std::string& theme){
    std::string text=theme;for(char& c:text)c=char(std::toupper(static_cast<unsigned char>(c)));return text;
}
inline std::array<SkinFile,2> skinFiles(const std::string& folder,const std::string& theme){
    const std::string name=themeCaption(theme);
    // Blue and Gold share the custom skin's Q-Link map; the plain skin has its own.
    const std::string qlinks=theme=="plain"?"Q-Links Plain":"Q-Links Blue";
    const std::string qlinksForce=theme=="plain"?"Q-Links - Force Plain":"Q-Links - Force Blue";
    return {SkinFile{folder+"/TUI "+name+".json",folder+"/TUI.json",
                     folder+"/"+qlinks+".json",folder+"/Q-Links.json"},
            SkinFile{folder+"/TUI - Force "+name+".json",folder+"/TUI - Force.json",
                     folder+"/"+qlinksForce+".json",folder+"/Q-Links - Force.json"}};
}
inline std::string Vitaleon::skinFolder()const{return mpc::pluginFolder()+"/Plugin Skins";}
inline std::string Vitaleon::skinThemePath()const{return mpc::pluginFolder()+"/Skin.json";}
inline std::string skinThemeOfText(const std::string& text){
    // A gold skin names its images with the gold- prefix, the plain skin names no
    // images at all, and a blue skin references .png files. 0.0.47 minified the
    // files, so their sizes no longer tell the themes apart (Blue and Gold differ
    // only by that prefix).
    if(text.find("\"gold-")!=std::string::npos)return "gold";
    if(text.find(".png")==std::string::npos)return "plain";
    return "blue";
}
inline std::string Vitaleon::detectSkinTheme()const{
    // A theme counts as active only when every skin file the folder ships holds it,
    // so a half-switched folder is repaired at the next load instead of being
    // reported as the drawn theme. Each active TUI file is read once; the small
    // Q-Link maps must match their variant too, or a stale map would survive a
    // switch back from the plain skin.
    namespace fs=std::filesystem;const std::string folder=skinFolder();
    const auto activeFiles=skinFiles(folder,"blue");   // active names are the same for every theme
    std::array<std::string,2> activeTheme;std::array<bool,2> activePresent{{false,false}};
    for(size_t i=0;i<activeFiles.size();++i){
        std::vector<uint8_t> bytes;
        if(mpc::readFile(activeFiles[i].active,bytes)){
            activePresent[i]=true;
            activeTheme[i]=skinThemeOfText(std::string(bytes.begin(),bytes.end()));
        }
    }
    for(const char* theme:{"blue","gold","plain"}){
        bool known=false,matching=true;
        const auto files=skinFiles(folder,theme);
        for(size_t i=0;i<files.size();++i){
            const auto& file=files[i];
            std::error_code variantError,activeError;
            if(!fs::is_regular_file(file.variant,variantError))continue;
            if(!fs::is_regular_file(file.active,activeError))continue;
            known=true;
            if(!activePresent[i]||activeTheme[i]!=theme){matching=false;break;}
            std::error_code qvariantError,qactiveError;
            if(fs::is_regular_file(file.qvariant,qvariantError)){
                if(!fs::is_regular_file(file.qactive,qactiveError)){matching=false;break;}
                std::vector<uint8_t> qactive,qvariant;
                if(!mpc::readFile(file.qactive,qactive)||!mpc::readFile(file.qvariant,qvariant)||qactive!=qvariant){matching=false;break;}
            }
        }
        if(known&&matching)return theme;
    }
    return std::string();
}
inline std::string Vitaleon::readSkinTheme()const{
    std::vector<uint8_t> bytes;std::string theme;
    if(mpc::readFile(skinThemePath(),bytes)){
        try{
            const Json state=Json::parse(bytes.begin(),bytes.end());
            if(state.is_object()&&state.value("format",0)==1&&state.count("theme")&&state.at("theme").is_string())
                theme=state.at("theme").get<std::string>();
        }catch(const std::exception&){/* a broken file means the build's default skin */}
    }
    return theme=="blue"||theme=="gold"||theme=="plain"?theme:std::string();
}
inline bool copySkinFile(const std::string& source,const std::string& target){
    // Temp file and rename per file, like Favourites.json: a power cut mid-copy leaves
    // the previous skin instead of a truncated one the host cannot draw.
    const std::string temp=target+".tmp";std::error_code ec;
    std::filesystem::copy_file(source,temp,std::filesystem::copy_options::overwrite_existing,ec);
    if(!ec)std::filesystem::rename(temp,target,ec);
    if(ec){std::error_code ignored;std::filesystem::remove(temp,ignored);return false;}
    return true;
}
inline bool Vitaleon::installSkinTheme(const std::string& theme,std::string& error){
    namespace fs=std::filesystem;const std::string folder=skinFolder();bool copied=false;
    for(const auto& file:skinFiles(folder,theme)){
        std::error_code absent;
        if(!fs::is_regular_file(file.variant,absent))continue;   // not shipped for this product
        if(!copySkinFile(file.variant,file.active)){error="READ-ONLY FOLDER";return false;}
        copied=true;
        std::error_code qabsent;
        if(fs::is_regular_file(file.qvariant,qabsent)){
            if(!copySkinFile(file.qvariant,file.qactive)){error="READ-ONLY FOLDER";return false;}
        }
    }
    if(!copied){error="NO "+themeCaption(theme)+" SKIN";return false;}
    return true;
}
inline void Vitaleon::prepareSkinTheme(){
    // Called from the constructor, before the host reads this load's skin. It only
    // copies when the saved choice and the shipped skin disagree, so an ordinary
    // start never rewrites the skin files.
    skinTheme_=detectSkinTheme();skinThemeChoice_=readSkinTheme();
    if(skinThemeChoice_.empty()){
        skinThemeChoice_=skinTheme_;
        skinThemeMessage_=skinTheme_.empty()?"SKIN NOT FOUND":themeCaption(skinTheme_)+" ACTIVE";
        return;
    }
    if(skinThemeChoice_==skinTheme_){skinThemeMessage_=themeCaption(skinThemeChoice_)+" ACTIVE";return;}
    std::string error;
    if(installSkinTheme(skinThemeChoice_,error)){skinTheme_=skinThemeChoice_;skinThemeMessage_=themeCaption(skinThemeChoice_)+" ACTIVE";}
    else skinThemeMessage_=themeCaption(skinThemeChoice_)+" - "+error;
}
inline void Vitaleon::publishSkinThemes(){
    // A radio, not a switch: the lit button names the theme the next load draws, so
    // the page never claims the screen is already painted in the other one.
    if(themeBlue_>=0)publishNormalised(themeBlue_,skinThemeChoice_=="blue"?1.f:0.f);
    if(themeGold_>=0)publishNormalised(themeGold_,skinThemeChoice_=="gold"?1.f:0.f);
    if(themePlain_>=0)publishNormalised(themePlain_,skinThemeChoice_=="plain"?1.f:0.f);
}
inline void Vitaleon::chooseSkinTheme(const std::string& theme){
    if(theme!="blue"&&theme!="gold"&&theme!="plain")return;
    skinThemeChoice_=theme;
    {std::lock_guard<std::mutex> lock(skinMutex_);
     skinThemeMessage_=theme==skinTheme_?themeCaption(theme)+" ACTIVE":themeCaption(theme)+" - RELOAD PLUGIN";}
    skinThemeDirty_.store(true,std::memory_order_relaxed);
    publishSkinThemes();browserDisplayDirty_.store(true);requestService(false);
}
inline void Vitaleon::skinThemeChanged(int index,float plain){
    // The host toggles a bool, so a tap on the lit theme writes 0. That is no choice:
    // put the radio back and change nothing.
    if(plain<=0.5f){publishSkinThemes();return;}
    chooseSkinTheme(index==themeBlue_?"blue":index==themeGold_?"gold":"plain");
}
inline bool Vitaleon::formatSkinTheme(int index,std::string& out){
    if(index!=themeStatus_)return false;
    std::lock_guard<std::mutex> lock(skinMutex_);out=skinThemeMessage_;return true;
}
inline void Vitaleon::saveSkinTheme(){
    const Json state={{"format",1},{"theme",skinThemeChoice_}};
    const std::string path=skinThemePath(),temp=path+".tmp",text=state.dump();
    std::FILE* file=std::fopen(temp.c_str(),"wb");
    bool written=false;
    if(file!=nullptr){written=std::fwrite(text.data(),1,text.size(),file)==text.size();std::fclose(file);}
    std::lock_guard<std::mutex> lock(skinMutex_);
    if(!(written&&std::rename(temp.c_str(),path.c_str())==0)){
        // A read-only install folder (a locked card, a read-only drive) keeps the
        // choice for this session and says so instead of pretending it was saved.
        std::remove(temp.c_str());
        skinThemeMessage_=themeCaption(skinThemeChoice_)+" - NOT SAVED";
        return;
    }
    skinThemeMessage_=skinThemeChoice_==skinTheme_?themeCaption(skinThemeChoice_)+" ACTIVE":themeCaption(skinThemeChoice_)+" - RELOAD PLUGIN";
}
inline void Vitaleon::serviceSkinTheme(){
    if(!skinThemeDirty_.exchange(false,std::memory_order_relaxed))return;
    saveSkinTheme();browserDisplayDirty_.store(true);
}

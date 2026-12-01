// SPDX-License-Identifier: GPL-3.0-or-later
// 0.3.55 (user request): the APPEARANCE page switches between the two shipped
// skins. A skin is a host document that is read when the plugin loads; its format
// has no theme switch, so nothing can repaint a running screen. The choice is
// therefore stored in Skin.json next to the plugin and the matching variant is
// copied over the active skin file at the next load. Only the constructor and the
// service thread touch these files, never the audio thread.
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
struct SkinFile{std::string variant,active;};
inline std::array<SkinFile,2> skinFiles(const std::string& folder,const std::string& theme){
    return {SkinFile{folder+"/TUI "+theme+".json",folder+"/TUI.json"},
            SkinFile{folder+"/TUI - Force "+theme+".json",folder+"/TUI - Force.json"}};
}
inline std::string themeCaption(const std::string& theme){
    std::string text=theme;for(char& c:text)c=char(std::toupper(static_cast<unsigned char>(c)));return text;
}
inline std::string Vitaleon::skinFolder()const{return mpc::pluginFolder()+"/Plugin Skins";}
inline std::string Vitaleon::skinThemePath()const{return mpc::pluginFolder()+"/Skin.json";}
inline std::string Vitaleon::detectSkinTheme()const{
    // The two variants differ in size by megabytes, so the shipped skin names itself
    // without parsing five megabytes. A theme counts as active only when every skin
    // file the folder ships holds it, so a half-switched folder is repaired at the
    // next load instead of being reported as the drawn theme.
    namespace fs=std::filesystem;const std::string folder=skinFolder();
    for(const char* theme:{"blue","gold"}){
        bool known=false,matching=true;
        for(const auto& file:skinFiles(folder,theme)){
            std::error_code variantError,activeError;
            const auto variant=fs::file_size(file.variant,variantError);
            if(variantError)continue;
            const auto active=fs::file_size(file.active,activeError);
            if(activeError)continue;
            known=true;if(active!=variant)matching=false;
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
    return theme=="blue"||theme=="gold"?theme:std::string();
}
inline bool Vitaleon::installSkinTheme(const std::string& theme,std::string& error){
    // Temp file and rename per file, like Favourites.json: a power cut mid-copy leaves
    // the previous skin instead of a truncated one the host cannot draw.
    namespace fs=std::filesystem;const std::string folder=skinFolder();bool copied=false;
    for(const auto& file:skinFiles(folder,theme)){
        std::error_code absent;
        if(!fs::is_regular_file(file.variant,absent))continue;   // not shipped for this product
        const std::string temp=file.active+".tmp";std::error_code ec;
        fs::copy_file(file.variant,temp,fs::copy_options::overwrite_existing,ec);
        if(!ec)fs::rename(temp,file.active,ec);
        if(ec){std::error_code ignored;fs::remove(temp,ignored);error="READ-ONLY FOLDER";return false;}
        copied=true;
    }
    if(!copied){error="NO "+themeCaption(theme)+" SKIN";return false;}
    return true;
}
inline void Vitaleon::prepareSkinTheme(){
    // Called from the constructor, before the host reads this load's skin. It only
    // copies when the saved choice and the shipped skin disagree, so an ordinary
    // start never rewrites five megabytes.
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
}
inline void Vitaleon::chooseSkinTheme(const std::string& theme){
    if(theme!="blue"&&theme!="gold")return;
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
    chooseSkinTheme(index==themeBlue_?"blue":"gold");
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

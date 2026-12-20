// SPDX-License-Identifier: GPL-3.0-or-later
// Andersson Audio, 2026-11-13. MPC control surface around the complete Vital graph.
#pragma once
#include "ControlCatalog.h"
#include "PortableAssets.h"
#include "AssetValidation.h"
#include "engine/synth_parameters.h"
#include "engine/modulation_connection_processor.h"
#include "engine/line_generator.h"
#include "engine/value_switch.h"
#include "engine/sample_source.h"
#include "wavetable/wavetable_creator.h"
#include "wavetable/wave_source.h"
#include "dsp/wav.h"
#include <thread>
#include <mutex>
#include <chrono>
#include <filesystem>
#include <map>
#include <fstream>
#include <set>
#include <cctype>
#include <deque>
#include <random>
#include <map>
#include <condition_variable>
#ifdef __linux__
#include <semaphore.h>
#include <pthread.h>
#endif
#include "StorageBrowser.h"

// A sound's category is the style its own file names (0.0.36, user request): Vital
// writes the tag in `preset_style` next to `preset_name`, and its nine values are the
// category list. The file decides, not the name: "BA Acid Reso" is a Bass sound, and
// a preset without the tag belongs to All alone.
inline bool presetStyleIs(const std::string& style,const std::string& category){
    if(style.size()!=category.size())return false;
    for(size_t i=0;i<style.size();++i)
        if(std::toupper((unsigned char)style[i])!=std::toupper((unsigned char)category[i]))return false;
    return true;
}
class Vitaleon : public VitaleonLegacy {
public:
    // 0.4.0: the full graph is the only engine. Voices and Bench are the two legacy
    // slots that remain (polyphony, benchmark arming), so the retired mode flag is
    // the first free index after them; it stays pinned to 1.
    static constexpr int FullMode=2;
    Vitaleon();
    ~Vitaleon() override;
    void prepare(double sampleRate,int maxBlock) override;
    void reset() override { resetBenchArmed_.store(!getBool(Bench));resetPending_.store(true); }
    void process(mpc::ProcessContext& ctx) override;
    void parameterChanged(int index,float plain) override;
    void saveExtraState(std::vector<uint8_t>& out) override;
    void loadExtraState(const uint8_t* data,size_t size) override;
    void stateRestored(uint32_t count,bool extra) override;
    void restoreParameter(int index,float normalized) override {publishNormalised(index,normalized);syncList(index);}
    void beginStateTransaction(bool writing) override;
    void endStateTransaction(bool writing) override;
    void programSelected(int index) override;
    bool formatValue(int index,float plain,std::string& out) override;
    int numPrograms() const override;
    const char* programName(int index) const override;
    void setProgram(int index) override;
    int controlIndex(const std::string& name)const { auto i=indices_.find(name);return i==indices_.end()?-1:i->second; }
    // Direct integration tests may wait for asynchronous graph/asset edits here.
    bool busy() const {return gate_.load()!=0 || inspectCurve_.load() || browserPending_.load()!=0 || requested_.load()!=completed_.load();}
    // 0.0.15 (user request): one default for both devices. A VITALEON_FORCE branch
    // answered "off" here and limited the redraws to the oscillator pages, but no build
    // defines that macro, so the branch only made the code look as if a Force started
    // differently. LIVE GRAPHICS is the switch on APPEARANCE, and it alone decides.
    bool visualsEnabled()const{return getBool(visualEnabled_);}
    bool waveVisualsEnabled()const{return visualsEnabled();}
    bool oscImagesEnabled()const{return oscImages_<0||getBool(oscImages_);}
#ifdef VITALEON_TEST
    std::array<double,6> testImportTimings(const nlohmann::json& data){
        std::lock_guard<std::mutex> life(lifecycleMutex_);std::lock_guard<std::mutex> state(stateMutex_);
        using Clock=std::chrono::steady_clock;std::array<double,6> times{};auto t=Clock::now();
        auto mark=[&](int i){auto now=Clock::now();times[i]=std::chrono::duration<double,std::milli>(now-t).count();t=now;};
        loadPreset(data);mark(0);syncFullControls(true,true);mark(1);connectRoutes();mark(2);engine_->checkOversampling();mark(3);warmGraph();mark(4);refreshProxies();mark(5);return times;
    }
    void testImport(const nlohmann::json& data,const std::string& sourceLabel={}){std::lock_guard<std::mutex> life(lifecycleMutex_);std::lock_guard<std::mutex> state(stateMutex_);fxWaitIdle();loadPreset(data,sourceLabel);syncFullControls(true,true);connectRoutes();engine_->checkOversampling();warmGraph();refreshProxies();}
    const nlohmann::json& testAssets()const{return savedAssets_;}
    // 0.3.54: the exported preset, so a check can load it back and compare the sound.
    nlohmann::json testBuildVitalPreset(){std::lock_guard<std::mutex> lock(stateMutex_);return buildVitalPreset(loadedName_);}
    // No pending flag here: the service loop would write a second file from the same tap.
    // The folder is explicit so a host run of the checks never writes into Content/.
    std::string testSaveVitalPreset(const std::string& folder){saveVitalPreset(folder);std::lock_guard<std::mutex> lock(stateMutex_);return loadMessage_;}
    std::string testPresetFolder()const{return mpc::contentPath("Presets/User");}
    const std::vector<std::string>& testImportNotes()const{return importNotes_;}
    int testTableCount(){return tableCount();}
    int testTableCursor()const{return tableCursor_;}
    int testSampleCount()const{return sampleCount();}
    int testSampleCursor()const{return sampleCursor_;}
    // The Init sound (every control at its default), as the "Init" program selects it.
    void testInit(){beginStateTransaction(true);for(size_t k=0;k<initValues_.size();++k)restoreParameter(int(k),param(int(k)).toNormalised(initValues_[k]));selectInit();endStateTransaction(true);reset();}
    // Deterministic deck order for tests/full_checks.cpp; the dice itself seeds from
    // std::random_device once per instance.
    // Held-key bookkeeping, for the tests: a stray entry becomes a sustained voice the
    // next time a rebuild replays the held keys.
    int testHeld(int channel,int note)const{return held_[channel*128+note].load();}
    void testSeedRandom(uint32_t seed){std::lock_guard<std::mutex> lock(randomDeckMutex_);randomRng_.seed(seed);randomDeck_.clear();randomDeckPool_.clear();randomDrawn_=0;randomDeckCategory_=-1;}
    // Re-read the favourites file, for the checks: same path as a fresh instance.
    void testReloadFavourites(){loadFavourites();refreshLibrary();}
    // Re-read the category file, for the checks: same path as a fresh instance.
    void testReloadCategories(){loadPresetCategories();refreshLibrary();}
    std::string testCategoriesPath()const{return presetCategoriesPath();}
    int testFocusedFile(){
        if(favouritesFiltered()){
            // The cursor walks the list the view shows, which the category narrows.
            ensureVisibleFiles();
            std::lock_guard<std::mutex> lock(visibleMutex_);
            return favouriteCursor_>=0&&favouriteCursor_<int(visibleFiles_.size())?visibleFiles_[size_t(favouriteCursor_)]:-1;
        }
        std::lock_guard<std::mutex> lock(browserMutex_);
        const std::string label=browserEntryLabel(browserCursor_);
        if(label.empty())return -1;
        for(size_t i=1;i<assets_[0].size();++i)if(assets_[0][i].label==label)return int(i);
        return -1;
    }
    int testLoadedFile(){
        std::lock_guard<std::mutex> lock(stateMutex_);
        for(size_t i=1;i<assets_[0].size();++i)
            if(assets_[0][i].path==selectedAsset_.path&&assets_[0][i].entry==selectedAsset_.entry)return int(i);
        return -1;
    }
    // The name a deck card stands for, so a check can prove which sound was dealt.
    std::string testPresetName(int file)const{return file>0&&file<int(assets_[0].size())?assets_[0][size_t(file)].name:std::string();}
    // The style the sound's own file names, so a check can prove which category it is in.
    std::string testPresetStyle(int file)const{
        if(file<=0||file>=int(assets_[0].size()))return {};
        std::lock_guard<std::mutex> lock(categoryMutex_);
        const auto found=presetStyle_.find(assets_[0][size_t(file)].label);
        return found==presetStyle_.end()?std::string():found->second;
    }
    // Read the styles now, for the checks: the plugin itself leaves the cold read to the
    // service loop, and the suite cannot wait for a thread it does not drive.
    void testScanStyles(){stylesPending_.store(false,std::memory_order_relaxed);readPresetStyles(true);refreshLibrary();}
    std::string testFavouritesPath()const{return favouritesPath();}
    // A fresh instance starts with the parameters at their default and fills the learned
    // keys from MidiLearn.json, exactly like the constructor does.
    void testReloadMidiLearn(){publish(libraryRandomNote_,-1);publish(libraryFavouriteNote_,-1);loadMidiLearn();applyMidiLearn();}
    std::string testMidiLearnPath()const{return midiLearnPath();}
    // The skin switch (FullTheme.inc): same paths and the same copy a load performs.
    std::string testSkinThemePath()const{return skinThemePath();}
    // 0.0.8: the LIBRARY status line is the browser's own text.
    std::string testBrowserStatus(){std::lock_guard<std::mutex> lock(browserMutex_);return browser_.status;}
    std::string testBrowserFolder(){std::lock_guard<std::mutex> lock(browserMutex_);return browser_.path;}
    void testRefreshBrowser(){std::lock_guard<std::mutex> lock(browserMutex_);if(browser_.path.empty()||browserJobs_.size()>=16)return;BrowserJob job{12,browser_.path,browser_.root};job.keepStatus=true;browserJobs_.push_back(std::move(job));browserPending_.fetch_add(1);}
    std::string testSkinThemeStatus(){std::lock_guard<std::mutex> lock(skinMutex_);return skinThemeMessage_;}
    bool testInstallSkinTheme(const std::string& theme){std::string error;return installSkinTheme(theme,error);}
    std::string testDetectSkinTheme()const{return detectSkinTheme();}
    // Engine checks start from the Init state instead of the first installed sound.
    void testNoStartSound(){startSound_.store(false);}
    bool testEngineSwitch(const std::string& key)const{for(const auto& b:bindings_)if(b.key==key)return b.value->value()!=0;return false;}
    // The constructor's updateNavigation() runs refreshProxies() before createControls()
    // has created the FX handles. Put them back into that state and refresh once.
    void testRefreshBeforeFxHandles(){
        const auto names=effectNames_,enabled=effectEnabled_;const int position=effectPosition_;
        effectNames_.fill(-1);effectEnabled_.fill(-1);effectPosition_=-1;
        refreshProxies();
        effectNames_=names;effectEnabled_=enabled;effectPosition_=position;}
    // How often publish() was called with an index that does not exist; stays 0.
    int testInvalidPublishes()const{return invalidPublishes_;}
#endif
private:
    using Json=nlohmann::json;
    struct Binding {int index;vital::Value* value;std::string key;float last=-100;bool structural=false;};
    struct ProxyBank {int selector;std::vector<int> proxies;std::vector<std::vector<int>> targets;int selected=-1;};
    struct Route {int source,destination;bool connected=false;vital::modulation_change change{};};
    struct Asset {std::string label,path,entry,name,bank;};
    struct Catalog {std::string path,name;std::vector<Asset> files;std::vector<std::string> names;};
    std::shared_ptr<const Catalog> activeCatalog_,initialCatalog_;
    Asset selectedAsset_,pendingAsset_;
    bool externalPresetPending_=false;
    struct BrowserState {
        std::string path,root,status="Choose a drive, folder, then a bank.";
        std::vector<vitaleon_storage::Entry> entries,categoryEntries;
        int page=0;
        bool bank=false;
        bool categoryReady=false;
        unsigned categoryRevision=0;
    };
    // keepStatus: a refresh that a save queued must not overwrite the message the save just
    // published on the LIBRARY status line (user report: it read "OPEN a folder, LOAD a
    // sound." right after a SAVE). Every other job leaves the status its own.
    struct BrowserJob {int command;std::string path,root;int program=-1;bool keepStatus=false;};
    BrowserState browser_;
    // The browser is bounded by the plugin Content folder so Content/Banks is reachable
    // from the preset folder; PRESETS jumps to pluginPresetsRoot_.
    std::filesystem::path pluginContentRoot_,pluginPresetsRoot_;
    mutable std::mutex browserMutex_;
    std::deque<BrowserJob> browserJobs_;
    std::atomic<int> browserPending_{0};
    std::atomic<int> libraryFocusPending_{-1};
    std::atomic<bool> libraryFocusRequested_{false},hostProgramSelection_{false};
    int storageCommands_=-1,storageRows_=-1,storagePath_=-1,storageStatus_=-1,storagePage_=-1,activeBankText_=-1;
    int storageAvailable_=-1;
    int uiGroup_=-1,uiPage_=-1,uiSection_=-1,uiKnobs_=-1,uiBank_=-1;
    int uiModPage_=-1;  // the MOD tab's one strip: LFO 1..8, MATRIX..CURVE, picker
    int uiSectionTab_=-1; // legacy 56-step strip slot, kept so no parameter index moves
    int groupSection_[7]={-1,-1,-1,-1,-1,-1,-1}; // one 8-step strip per group
    int groupPage_[7]={-1,-1,-1,-1,-1,-1,-1},groupSlot_[7]={-1,-1,-1,-1,-1,-1,-1};
    // The parameters each group's nine Q-Link slots point at, i.e. the last section
    // that group showed (0.3.34). The Force tab bar never calls back, so a tab can
    // become visible while the plugin still believes in another page; these let
    // refreshNavigation() keep every group's slots filled, so the host paints real
    // values on a tab's first visit instead of the 0 a fresh slot was created with.
    std::array<std::array<std::atomic<int>,16>,7> groupTargets_{};
    // Last page/section a group's slots were filled from; keeps the audio thread
    // from rebuilding all seven groups on every block.
    std::array<std::atomic<int>,7> groupPageSeen_{},groupSectionSeen_{};
    // What the host still has to hear about the Q-Link slots (0.3.23). A moving control
    // must not call into the host: 0.3.22 sent audioMasterAutomate on every movement and
    // redrew the page when the knob group changed, and the controls felt sluggish on the
    // device. The service thread sends these instead, the sound parameter and the page
    // redraw only once the control has rested for kSlotRestMs.
    static constexpr int kSlotRestMs=300;
    static constexpr int kSlotLiveMs=40;
    // How long a value the plugin announced stays an echo the host may write back.
    // The tolerance covers host float rounding; a real turn is one wheel step away.
    static constexpr long long kTrackEchoMs=500;
    static constexpr float kTrackEchoTolerance=1e-3f;
    std::array<std::atomic<int>,16> slotAutomated_{}; // sound parameter of a moved slot, -1 none
    std::atomic<int> slotStepped_{-1};                // switch or list that stepped: redraw it now
    std::atomic<bool> bankChanged_{false},bankRedraw_{false};
    std::atomic<long long> slotEditMs_{0};            // time of the last slot write, 0 = at rest
    // A moved screen control must also move the Q-Link the user is watching, and a
    // Track QControl must move the screen knob. These are sent throttled from the
    // service thread while the control turns, not only after it rests.
    std::atomic<int> liveProxy_{-1},liveTarget_{-1},liveGroup_{-1};
    // One engine parameter can sit in more than one group: filter_1_cutoff is both
    // HOME/Cutoff (group 0) and FILTER 1/Cutoff (group 2). The mirror must announce
    // every matching screen slot, not only the first group it finds, or the visible
    // FILTER knob never receives audioMasterAutomate. The service thread sends this
    // short list throttled, like the single liveGroup_ before it.
    static constexpr int kLiveGroups=16;
    std::array<std::atomic<int>,kLiveGroups> liveGroups_{};
    std::atomic<int> liveGroupCount_{0};
    std::atomic<long long> liveWriteMs_{0},liveSentMs_{0};
    std::atomic<bool> liveDirty_{false};             // a write arrived since the last live send
    std::atomic<int> trackDisplaySlot_{-1},trackEchoSlot_{-1};
    std::atomic<float> trackEchoValue_{0.0f};
    std::atomic<long long> trackEchoUntilMs_{0},trackDisplaySentMs_{0},trackEditMs_{0};
    bool writingSlot_=false;                          // set only around applySlot's setNormalised
    static long long nowMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
    void noteLive(int proxy,int target,int group);
    void noteLiveGroups(int proxy,int target,const int* groups,int count);
    void flushSlotNotifications();
    // Matrix table and its two-step target picker (helper views are hidden).
    int matrixView_=-1,pickGroupView_=-1,pickTargetView_=-1,routeTargetProxy_=-1,uiPick_=-1,routingView_=-1,appearanceView_=-1;
    void navigateTo(int page,int section);
    struct SurfaceView {int group,member;std::vector<std::vector<int>> sections;bool hidden=false;};
    std::vector<SurfaceView> surfaceViews_;
    std::array<std::atomic<int>,16> uiTargets_{};
    std::array<int,7> rememberedPages_{};
    std::vector<int> rememberedSections_; // the subtab each page was left on
    std::mutex navigationMutex_;
    void createStorage();
    std::filesystem::path browserContentRoot()const;
    std::filesystem::path browserRootFor(const std::filesystem::path& path,const std::filesystem::path& root)const;
    bool storageChanged(int index);
    bool formatStorage(int index,std::string& out);
    bool formatRouting(int index,std::string& out);
    void serviceBrowser();
    void serviceBrowserCategory();
    void resetBrowserCategory(); // caller holds browserMutex_
    const std::vector<vitaleon_storage::Entry>& browserEntries()const; // caller holds browserMutex_
    std::atomic<bool> browserCategoryPending_{false};
    void publishBrowser();
    void publishBrowserFocus(); // caller holds browserMutex_
    // Hearts of the LIBRARY rows (user report: while navigating they kept the state of
    // the first list). A heart belongs to a preset, so the readouts follow the rows of the
    // view that is on screen: 0 no heart (drive, folder, bank, empty row), 0.5 an outline,
    // 1 a favourite.
    void publishBrowserHearts(); // caller holds browserMutex_
    void publishHeartState(int row,const std::string& label);
    std::string browserFavouriteLabel(int row); // caller holds browserMutex_
    std::string browserEntryLabel(int at); // caller holds browserMutex_
    std::string favouriteLabelForRow(int row);  // the row's key in the view that is on screen
    static std::string presetLabelKey(const std::string& path,const std::string& entry);
    // The wheel of the plugin list loads the entry it lands on once it rests, the same
    // way the table picker does: a spin only acts on the entry it stops at.
    bool queueBrowserRowLocked(int row); // caller holds browserMutex_
    bool queueBrowserRow(int row);
    void serviceBrowserLoad();
    void serviceFavouriteLoad();
    std::atomic<long long> browserLoadDue_{0};
    std::atomic<int> browserLoadRow_{-1};
    std::atomic<long long> favouriteLoadDue_{0};
    std::atomic<int> favouriteLoadAt_{-1};
    static constexpr long long kBrowserLoadMs=150;
    std::shared_ptr<const Catalog> indexBank(const std::string& path);
    void installCatalog(std::shared_ptr<const Catalog> catalog,bool lifecycleHeld=false);
    void createNavigation();
    void updateNavigation();
    void syncSlotNames();
    bool applySlot(int slot,float plain,int group=-1);
    int groupMemberPage(int group,int member);
    int tabMemberIndex(int page);
    bool navigationChanged(int index,float plain);
    void refreshNavigation();
    void syncGroupTargets(int group);
    void syncSectionTargets();
    int slotDisplayTarget(int group,int slot)const;
    // Run-time list selectors: the wheel's coarse fraction moves one entry (listStep).
    float listRaw_[6]{};int listIndex_[6]{};long long listMs_[6]{};float listTravel_[6]{};
    float listExposed_[6]{};float listExposedPrev_[6]{};long long listNotifyMs_[6]{};bool listEchoUsed_[6]{};
    void listStep(int index,float plain);
    void publishList(int index,float plain); // sets a selector and its list cache
    void syncList(int index);                // resyncs the cache after a state restore
    int listSlot(int index) const; // the list cache slot of a selector, -1 if none
    // Table picker (0.3.35): the wheel moves a cursor, the entry loads at rest.
    // tools/generate_surface.py reads this number to lay out the same page.
    static constexpr int kTableRows=6;
    // The cursor knob binds to a discrete step parameter: the host moves a plain
    // parameter by 1/100 of its range per wheel click, but honours the steps of a
    // handle that the skin gave replacementStrings. One click is one table then.
    static constexpr int kTableSteps=512;
    int tableOpen_=-1,tableCommands_=-1,tableRows_=-1,tableRowStates_=-1,tableRowNames_=-1,tableRowFolders_=-1,tablePosition_=-1,tableStatus_=-1,tableNameReadout_=-1;
    int tableRandom_=-1,tableRandomFlash_=-1;
    int tableViewTarget_=-1,tableViewPage_=-1,tableViewStep_=-1;
    int tableCursor_=0;
    // Sample picker (0.3.44, user request): the SAMPLE page's file fader became the
    // same six-row list the wavetable picker uses. One sample engine per plugin, so the
    // rows write sample_select directly instead of a per-oscillator slot.
    static constexpr int kSampleRows=6;
    static constexpr int kSampleSteps=512;
    int sampleRows_=-1,sampleRowStates_=-1,sampleRowNames_=-1,sampleRowFolders_=-1,samplePosition_=-1,sampleViewStep_=-1;
    int sampleCursor_=0;
    void createSampleList();
    void createSampleStep();
    void publishSampleList();
    void showSampleCursor(int entry);
    bool sampleChanged(int index,float plain);
    bool formatSampleList(int index,std::string& out);
    int sampleCount()const;
    int samplePageCount()const;
    int sampleRowAt(int row)const;
    std::mutex tableMutex_; // guards assets_[1]: RELOAD may swap it while the host reads
    void createTables();
    void createTableStep();
    void createGroupSections();
    void syncSectionFromStrip();
    void publishTables();
    void showTableCursor(int entry);
    int drawRandomTable();
    void serviceTableRandomFlash();
    void serviceRandomFlash();
    void serviceSaveFlash();
    void serviceRandomMidi();
    void serviceFavourites();
    void serviceMidiLearn();
    static std::string midiLearnPath();
    void loadMidiLearn();
    void applyMidiLearn();
    void saveMidiLearn();
    static std::string favouritesPath();
    static std::string presetCategoriesPath();
    static std::string presetStylesPath();
    std::string assetStyle(const Asset& asset);
    bool readPresetStyles(bool force);
    void serviceStyles();
    // 0.0.40 (user request): a category set has to filter the list at once, so a
    // pending read happens on that turn instead of waiting for the service thread.
    void ensureStylesReady();
    void loadFavourites();
    void saveFavourites();
    bool isFavourite(const std::string& label)const;
    void setFavourite(const std::string& label,bool wanted);
    void tableReload();
    int presetTableEntry(const Json& table,const std::string& pack);
    int presetSampleEntry(const Json& sample,const std::string& pack);
    void selectPresetAssets(bool ownTables,bool ownSample,const std::string& sourceLabel);
    std::string currentTableName(int oscillator);
    std::string currentSampleName();
    bool tableChanged(int index,float plain);
    bool formatTable(int index,std::string& out);
    int tableCount();
    int tablePageCount();
    std::string tableFolder(const Asset& asset);
    std::string tableText(const std::string& text,size_t limit);
    struct LibraryBank {std::string name;std::vector<int> files;};
    std::vector<LibraryBank> libraryBanks_;
    int factoryProgramCount_=0; // 1 = the "Init" program of a plugin without sounds, else 0
    std::vector<int> filePrograms_; // immutable after construction; native VST programs
    std::vector<float> initValues_; // plain values of the Init sound
    std::atomic<bool> startSound_{false}; // load the first installed sound on first prepare
    void selectInit();
    int libraryBank_=-1,libraryPage_=-1,libraryLoad_=-1,libraryPrevious_=-1,libraryNext_=-1,bankPrevious_=-1,bankNext_=-1;
    int libraryRows_=-1,libraryNames_=-1,libraryBankText_=-1,librarySelectedText_=-1,libraryLoadedText_=-1,libraryPageText_=-1;
    std::atomic<int> pendingPreset_{-1};
    // A plugin-started load must also move the host's program slot, or the name above
    // the plugin keeps the previous sound. When the open PRESET list is a browsed bank
    // that does not hold the sound, the list returns to all installed sounds instead.
    std::atomic<bool> programListHome_{false};
    // Random preset (0.3.35): a shuffled deck of the current bank's files. Drawing
    // without putting back means every installed sound plays once before any of them
    // can repeat, and a bank of N cannot show the same preset twice in a row. The
    // parameter lives at the very end of the list so no existing index moves.
    int libraryRandom_=-1,libraryRandomFlash_=-1,libraryRandomNote_=-1,libraryRandomLearn_=-1;
    // Favourites (0.3.37): one heart state per LIST row, plus a learnable MIDI note
    // that toggles the favourite of the loaded sound. Keyed by Asset::label, the stable
    // relative identity, and stored in Favourites.json in the plugin folder so it
    // survives projects and reboots (the plugin writes no preset files otherwise).
    int libraryFavouriteRow_=-1,libraryFavouriteNote_=-1,libraryFavouriteLearn_=-1;
    std::set<std::string> favourites_;mutable std::mutex favouritesMutex_;
    std::atomic<bool> favouritesDirty_{false};
    std::atomic<bool> favouriteLearnArmed_{false};
    std::atomic<int> favouriteLearnCaptured_{-1};
    std::atomic<bool> favouriteMidiPending_{false};
    // The two learned keys are settings, not project state (user report: a new instance
    // started with MIDI off). MidiLearn.json next to the plugin holds them; the parameters
    // stay the live copy the audio thread reads, and every new instance fills them from
    // the file, also after a project restore.
    std::atomic<int> randomNoteStored_{-1},favouriteNoteStored_{-1};
    std::atomic<bool> midiLearnDirty_{false};
    static std::string liveGraphicsPath();
    void loadLiveGraphics();
    void applyLiveGraphics(bool rememberIfMissing=false);
    void saveLiveGraphics();
    void serviceLiveGraphics();
    // Favourites-only view (0.3.38): while the toggle is on, the LIST shows nothing but
    // hearted presets. The file list is rebuilt from the label set, so a heart removed
    // inside the filtered view makes its row disappear.
    int libraryFavouritesOnly_=-1;
    // The heart is drawn from these readouts, not from the button's own handle: a display
    // handle the plugin publishes survives host repaints (same split as the dice flash),
    // while a host-owned button value came back as 0 as soon as a note was played.
    int libraryFavouriteState_=-1;
    // Heart badge in the LIBRARY message line: filled while the LOADED preset is a
    // favourite, so the line says at a glance whether the current sound is marked.
    int libraryLoadedFavourite_=-1;
    // Favourites list (0.3.39, user request): the FAVS view works like the wavetable
    // picker. The step handle has kFavouriteSteps replacementStrings, so one wheel click
    // is exactly one favourite; the page follows the cursor and the row readouts paint
    // which row the wheel points at.
    static constexpr int kFavouriteSteps=512;
    int libraryFavouriteStep_=-1,libraryFavouriteRowState_=-1;
    int favouriteCursor_=0;
    // Row select and wheel push, appended last (user report: the push loaded the row the
    // hardware focus sat on while the wheel had moved the frame to another entry -- the
    // host keeps its focus on the tapped row instance, the plugin cannot move it). A tap
    // therefore only moves the list cursor, and the push acts on the cursor.
    int libraryRowSelect_=-1,libraryRowEnter_=-1;
    // LIBRARY > INIT (0.3.45, user request): a one-shot button that restores the Init
    // sound. Appended after every other parameter, so no existing index moves.
    int libraryInit_=-1;
    // LIBRARY > SAVE writes back to the loaded loose .vital source file. One-shot like
    // INIT; the service thread writes the file. Bank entries have no writable source file.
    int librarySave_=-1;
    // Press feedback for SAVE (user request: the button must feel pressed like INIT). The
    // command handle returns to 0 inside the tap and the file is written later on the
    // service thread, so the lit look comes from this display readout, like the dice.
    int librarySaveFlash_=-1;
    std::atomic<bool> presetSavePending_{false};
    // The dice and the LIBRARY list show one category at a time, and a sound's category
    // is the style in its own file (0.0.36, user request: `preset_style`, nine tags).
    // 0.0.30 (user request): the cell is an int whose range is the list in
    // Content/PresetCategories.json, exactly like the PRESET cell's range is the
    // installed sounds, and formatValue() prints the name the slot stands for. The list
    // is read when the instance is created, before this parameter exists, so editing
    // that file needs no build; a file the read finds unusable keeps the built-in list
    // here, the nine Vital styles.
    static constexpr int kPresetCategoryLimit=32;
    int libraryCategory_=-1;
    mutable std::mutex categoryMutex_;
    std::vector<std::string> presetCategories_{"All","BASS","LEAD","KEYS","PAD","PERCUSSION","SEQUENCE","EXPERIMENT","SFX","TEMPLATE"};
    // The LIBRARY list holds the sounds of the chosen category only, so its rows are the
    // n-th match of the bank (or of the heart set) instead of the n-th file. The view is
    // rebuilt when the bank, the category, the heart set or the category list changes,
    // never per repaint; the revisions make a heart tap or a re-read of the file count.
    mutable std::mutex visibleMutex_;
    mutable std::vector<int> visibleFiles_;
    mutable int visibleBank_=-2,visibleCategory_=-1;
    mutable bool visibleFavourites_=false;
    mutable std::string visibleFolder_;
    mutable bool visibleFolderIsBank_=false;
    mutable unsigned visibleRevision_=0,visibleCategoryRevision_=0;
    std::atomic<unsigned> favouritesRevision_{0};
    std::atomic<unsigned> categoryRevision_{0};
    // The style of every preset, keyed by its label, under categoryMutex_: the scan may
    // fill it on the service thread while the list reads it (0.0.39).
    mutable std::map<std::string,std::string> presetStyle_;
    mutable std::mutex stylesMutex_;
    std::atomic<bool> stylesPending_{false};
    // A host that dumps or restores parameters writes values before it ever prepares
    // audio; SAVE must not put files on disk from such a write.
    std::atomic<bool> prepared_{false};
    int routeNext_[4]={-1,-1,-1,-1},routeText_=-1,routeModeText_=-1;
    // 0.3.47 (user report): the ROUTING page is a radio now. One button per
    // source and destination plus the third mode button; the destination
    // parameters stay the engine's truth and these proxies only carry the light.
    int routePick_[4][4]={{-1,-1,-1,-1},{-1,-1,-1,-1},{-1,-1,-1,-1},{-1,-1,-1,-1}};
    int routeDestination_[4]={-1,-1,-1,-1};
    int routeParallel_=-1,routeModeF1F2_=-1,routeModeF2F1_=-1;
    int filterOn1_=-1,filterOn2_=-1;
    bool routingSync_=false;
    void refreshRouting();
    void initSound();
    void loadFavouriteAt(int at);
    // Focus of the plugin list (user report): the drive browser carries the same row
    // frame as the favourites list. The cursor is the entry the wheel points at, so the
    // list says where a tap acts from the first repaint on and after every manual load.
    int browserCursor_=0;
    mutable std::vector<int> favouritesFiles_;
    // Browser entry -> favourite key, built once from assets_[0] in createLibrary: a loose
    // preset is its path inside Content/Presets, a bank sound its archive path plus entry.
    std::map<std::string,std::string> presetLabels_;
    void rebuildFavouritesFiles() const;
    size_t favouriteCount()const;
    bool favouritesFiltered()const;
    std::mutex randomDeckMutex_;
    std::vector<int> randomDeck_,randomDeckPool_;size_t randomDrawn_=0;
    // The category the deck was built for (0.0.26): a new category clears the deck
    // even when the filtered pool it deals is the same list, so every switch starts
    // a fresh cycle.
    int randomDeckCategory_=-1;
    std::mt19937 randomRng_{std::random_device{}()};
    // Deadline that ends the press flash of the dice, in the same style as
    // browserLoadDue_: written by the tap, extended while a load runs, cleared by the
    // service loop. Long enough to be seen: the first repaint after a tap can only
    // arrive once the loading callback has returned.
    std::atomic<long long> randomFlashDue_{0};
    std::atomic<long long> tableRandomFlashDue_{0};
    // Same deadline for the SAVE button. It starts after the file is written, so the lit
    // look is not spent on the disk work.
    std::atomic<long long> saveFlashDue_{0};
    static constexpr long long kRandomFlashMs=400;
    // MIDI learn for the dice. The audio thread only records what it saw and never
    // touches a parameter; the service loop writes the note and starts the load,
    // exactly as if the dice had been tapped.
    std::atomic<bool> randomLearnArmed_{false};
    std::atomic<int> randomLearnCaptured_{-1};
    std::atomic<bool> randomMidiPending_{false};
    // UI caches must be refreshed explicitly after browser/state changes.
    // The service thread delivers host callbacks outside the engine locks.
    std::atomic<bool> browserDisplayDirty_{false};
    // The Force prints a Q-Link slot's parameter name on its screen strip, and the
    // group slots are proxies (user report: it read "Group 2 Slot 1" instead of the
    // control the knob turns). updateNavigation() marks this, the service thread
    // renames the slots before its display update, never on the audio thread.
    std::atomic<bool> slotNamesDirty_{false};
    std::string loadedName_="Built-in / current";
    // Names Vital stores for the four macros (macro1..macro4, beside preset_name).
    // They rename the macro parameters, because that is what HOME, the Q-Link strip
    // and the matrix readouts print: no skin text and no new parameter is involved.
    std::array<std::string,4> macroNames_{{"Macro 1","Macro 2","Macro 3","Macro 4"}};
    // True once a preset or a project brought names of its own; until then the controls
    // keep the names the catalog built them with, exactly as before.
    bool macroNamesSet_=false;
    std::array<std::string,4> macroDeclared_;
    // The four macro parameters by index, so the Q-Link slots can be captioned with the
    // preset's own name instead of the case-folded caption slotCaption() builds.
    std::array<int,4> macroControls_{{-1,-1,-1,-1}};
    bool isMacroControl(int index)const{for(int i=0;i<4;++i)if(index>=0&&macroControls_[size_t(i)]==index)return true;return false;}
    int homeControls_=-1;
    int homeFilter_=-1;
    std::array<int,7> homeFullTargets_{};
    int homeTarget(int slot)const{return homeFullTargets_[slot];}
    void refreshHome(){if(homeControls_>=0)for(int i=0;i<7;++i)publishNormalised(homeControls_+i,getNormalised(homeTarget(i)));if(homeFilter_>=0)publishNormalised(homeFilter_,getNormalised(controlIndex("filter_1_on")));}
    std::vector<Binding> bindings_;
    std::map<std::string,int> indices_;
    std::vector<ProxyBank> banks_;
    std::array<Route,64> routes_{};
    std::vector<std::string> sources_,destinations_;
    std::vector<vital::Output*> sourceOutputs_;
    std::array<std::vector<Asset>,4> assets_; // presets, tables, samples, LFO shapes
    std::array<int,3> tableSelect_{};
    int presetSelect_=-1,sampleSelect_=-1,lfoShapeSelect_=-1,loadStatus_=-1;
    int loadText_=-1;
    int lfoSelect_=-1,envSelect_=-1,routeSelect_=-1;
    int pointSelect_=-1,pointX_=-1,pointY_=-1,pointCurve_=-1,pointCount_=-1;
    int lfoShape_=-1,lfoSmooth_=-1;
    int visualEnabled_=-1;int oscImages_=-1;
    std::atomic<int> liveGraphicsPreference_{-1};
    std::atomic<int> oscImagesPreference_{-1};
    std::atomic<bool> liveGraphicsDirty_{false};
    std::atomic<bool> oscImagesDirty_{false};
    std::array<int,3> waveReadout_{};
    std::array<int,3> waveBankReadout_{};
    int curveBankReadout_=-1;
    std::array<int,3> wavePosition_{};
    // Live position of each oscillator's wave frame (base value plus modulations).
    std::array<vital::Value*,3> wavePositionValue_{};
    int graphTurn_=0; // audio thread: the oscillator whose graph the rotation refreshes
    int lfoReadout_=-1,modReadout_=-1,envReadout_=-1,curveReadout_=-1;
    int lfoPhaseReadout_=-1;
    std::array<vital::Output*,3> waveMono_{},wavePoly_{};
    std::array<vital::ValueSwitch*,3> waveMonoSwitch_{},wavePolySwitch_{};
    std::array<const vital::StatusOutput*,8> lfoStatus_{},lfoPhase_{};
    std::array<int,8> lfoSource_{}; // index of lfo_N in sources_
    std::array<const vital::StatusOutput*,6> envStatus_{};
    std::array<std::array<float,128>,3> waveform_{};
    Json savedAssets_=Json::object(),stagedState_;
    std::string loadMessage_="Ready";
    std::vector<std::string> importNotes_; // what the last import left out
    std::shared_ptr<const Catalog> indexFolder(const std::string& folder);
    std::mutex stateMutex_; // ONLY non-audio state/asset service uses this.
    std::atomic<int> gate_{0}; // 0=audio owns engine, 1=park requested, 2=parked, 3=resume
    std::atomic<unsigned> requested_{0},completed_{0};
    std::atomic<bool> graphRebuild_{false};
    std::atomic<bool> quit_{false},resetPending_{false},replayNotes_{false};
    std::atomic<bool> resetBenchArmed_{true};
    std::atomic<unsigned> curveEdits_{0};
    std::atomic<bool> curveSelectionChanged_{true};
    std::atomic<bool> inspectCurve_{false};
    std::atomic<bool> programReset_{false};
    std::mutex lifecycleMutex_; // serialize prepare and non-audio service only
    std::thread service_;
    std::array<std::atomic<int>,2048> held_{};
    // Graph readouts already sent to the host (service thread only).
    std::chrono::steady_clock::time_point lastVisual_{};
    // Graph refresh (0.3.18). Measured on the Live II: every audioMasterAutomate call for
    // a readout can delay the MPC's audio callback (240 late callbacks in 10 s at 780
    // calls/s, still 28 in 7 s at 174 calls/s; real-time priority or calling from the
    // audio thread change nothing). ONE audioMasterUpdateDisplay per picture refreshes
    // all readouts and caused no late callback. The audio thread bumps visualVersion_
    // when a value of the visible graph changed; the service thread then asks for one
    // display update, at most every visualIntervalMs_.
    std::atomic<unsigned> visualVersion_{0};unsigned visualShown_=0;std::atomic<int> visualIntervalMs_{50};
    // Graph resolution; tools/generate_surface.py reads these four numbers.
    static constexpr int kWaveColumns=128,kWaveLevels=108,kCurveColumns=192,kCurveLevels=96;
    int waveColumn(int osc,int column)const{return column<96?waveReadout_[size_t(osc)]+column:waveBankReadout_[size_t(osc)]+column-96;}
    int curveColumn(int column)const{return column<96?curveReadout_+column:curveBankReadout_+column-96;}
#ifdef VITALEON_GFXDIAG
    // Device measurement (never in a release): the plugin holds a chord itself while
    // any page except HOME is open. On an OSC page it cycles four refresh rates
    // (10, 15, 20, 30 pictures a second), 4 s each; any other page is the baseline.
    // HOME draws the figures (the status parts the report writes).
    struct GfxStat{std::atomic<long> blocks{0},late{0},sumUs{0},maxUs{0},maxGapUs{0},maxWaitUs{0},calls{0},callSumUs{0},callMaxUs{0},frames{0};};
    std::array<GfxStat,5> gfx_;std::atomic<int> gfxMode_{-1};long gfxFrames_=0,gfxSince_=0;bool gfxHeld_=false;int gfxLine_=0;long gfxWaitUs_=0;
    std::chrono::steady_clock::time_point gfxLastStart_{},gfxLastReport_{};
    void gfxStep(int frames);void gfxReport();
#endif
    void notifyVisuals();
    bool ready_=false;
    bool asleep_=false;int silentFrames_=0; // audio thread only
    // ---- Effects on a second core -------------------------------------------
    // Measured on the Live II, the effect chain costs about 16 % of a 128-frame
    // block on top of the voices. Vital's voices share intermediate buffers and
    // cannot run in parallel, but voices and effect chain can form a pipeline:
    // the audio thread renders the voices of chunk k while the worker renders
    // the effects of chunk k-1. Output is delayed by kFxLatency samples.
    // Rule: the worker is idle (fxWaitIdle) whenever anything but
    // SoundEngine::processStageA touches the engine.
    struct FxSignal{
#ifdef __linux__
        sem_t semaphore;FxSignal(){sem_init(&semaphore,0,0);}~FxSignal(){sem_destroy(&semaphore);}
        void post(){sem_post(&semaphore);}void wait(){while(sem_wait(&semaphore)!=0){}}
#else
        std::mutex mutex;std::condition_variable condition;int count=0;
        void post(){{std::lock_guard<std::mutex> lock(mutex);++count;}condition.notify_one();}
        void wait(){std::unique_lock<std::mutex> lock(mutex);condition.wait(lock,[&]{return count>0;});--count;}
#endif
    };
    static constexpr int kFxRing=1024,kFxLatency=128;
    FxSignal fxSignal_;std::thread fxThread_;
    std::atomic<int> fxPending_{0};std::atomic<bool> fxQuit_{false},fxSplit_{false},fxWanted_{true};std::atomic<float> fxLoad_{0};
    std::array<std::array<float,kFxRing>,2> fxRing_{};int fxRead_=0,fxWrite_=kFxLatency;bool fxPriority_=false;
    void fxLoop();void fxWaitIdle();void fxReset();
public:
    void testSplit(bool enabled){fxWaitIdle();fxWanted_.store(enabled);fxReset();fxSplit_.store(enabled&&fxThread_.joinable()&&engine_->canSplit());}
    bool testSplitActive()const{return fxSplit_.load();}
private:
    // CPU guard (audio thread only). Measured on the Live II: one voice pair of a
    // dense preset costs about 22 % of a 128-frame block, effects another 16 %.
    // Instead of dropouts the oldest voices are stolen while the engine needs
    // more than 80 % of the block time; the limit recovers after 3 calm seconds.
    float cpuLoad_=0;int dynamicVoices_=32,guardUser_=-1;long guardHold_=0,calmFrames_=0;
    // Repeated housekeeping the render callback now skips when nothing changed.
    int lastVoiceLimit_=-1,lastStatusUpdates_=-1,proxyTurn_=0,proxyPage_=-2;
    void cpuGuard(float ratio,int frames);
public:
    std::atomic<float> testLoad_{-1.0f};
    int testDynamicVoices()const{return dynamicVoices_;}
private:
    // Effects that are switched on but mixed to exactly 0 (the usual "macro opens
    // the effect" preset design) are not processed. See planEffectBypass().
    struct FxBypass{int onParam=-1,mixParam=-1;vital::Value* onValue=nullptr;std::atomic<bool> eligible{false};std::atomic<unsigned> macros{0};};
    std::array<FxBypass,8> fxBypass_;std::array<int,4> macroParam_{{-1,-1,-1,-1}};
    std::atomic<bool> fxPlanDirty_{true};
    void planEffectBypass();
    // Display-refresh diagnostic (APPEARANCE page only): a free-running 2 s ramp
    // written to three parameters that differ only in how the host is told.
    int diagConfig_=-1,diagCount_=0,diagShown_=0;long diagFrames_=0;double diagSum_=0;
    std::array<std::atomic<int>,8> diagResult_{};std::atomic<int> diagBlock_{0},diagVersion_{0};
    void diagApply(int config);void diagStep(int frames);void diagReport();
#ifdef VITALEON_TEST
    std::vector<std::string> declaredNames_; // names as created, for the skin tools' dumps
#endif
public:
    bool testAsleep()const{return asleep_;}
    bool testSlotsAtRest()const{return slotEditMs_.load()==0;}
#ifdef VITALEON_TEST
    const std::string& testDeclaredName(int i)const{return declaredNames_[size_t(i)];}
    std::string testMacroName(int i)const{return i>=0&&i<4?macroNames_[size_t(i)]:std::string();}
    std::string testParamName(const std::string& id){for(int i=0;i<numParams();++i)if(param(i).id==id)return param(i).name;const int index=controlIndex(id);return index>=0?param(index).name:std::string();}
#endif
    void testClearLive(){liveProxy_=-1;liveTarget_=-1;liveGroup_=-1;liveGroupCount_=0;for(auto& g:liveGroups_)g.store(-1);liveWriteMs_=0;liveDirty_=false;}
    void testSetGroupTarget(int g,int i,int t){if(g>=0&&g<7&&i>=0&&i<16)groupTargets_[size_t(g)][size_t(i)].store(t,std::memory_order_relaxed);}
    void testRefreshNavigation(){refreshNavigation();}
private:
    // 0.3.55: the APPEARANCE page's skin switch. skinTheme_ is the theme the active
    // skin file holds, skinThemeChoice_ what Skin.json asks for; the two differ only
    // until the next load copies the chosen variant over the active file.
    int themeBlue_=-1,themeGold_=-1,themePlain_=-1,themeStatus_=-1;
    std::string skinTheme_,skinThemeChoice_,skinThemeMessage_;
    std::mutex skinMutex_;
    std::atomic<bool> skinThemeDirty_{false};
    void prepareSkinTheme();
    std::string readSkinTheme()const;
    std::string detectSkinTheme()const;
    std::string skinFolder()const;
    std::string skinThemePath()const;
    bool installSkinTheme(const std::string& theme,std::string& error);
    void chooseSkinTheme(const std::string& theme);
    void skinThemeChanged(int index,float plain);
    void publishSkinThemes();
    void saveSkinTheme();
    void serviceSkinTheme();
    bool formatSkinTheme(int index,std::string& out);
    int displayCountdown_=0,lastPreset_=0,lastSample_=0,lastShape_=0;
    std::array<int,3> lastTable_{{0,0,0}};
    double preparedRate_=44100,lastTimeline_=-1;
    int advancedSelector_=-1,advancedValue_=-1;
    int curveTarget_=-1,effectSlot_=-1,effectType_=-1,effectOrder_=-1,effectEarlier_=-1,effectLater_=-1,effectMove_=-1,effectPosition_=-1,mpeEnabled_=-1,mpeLower_=-1,mpeUpper_=-1;
    std::array<int,9> effectNames_{{-1,-1,-1,-1,-1,-1,-1,-1,-1}};
    std::array<int,9> effectSwitches_{{-1,-1,-1,-1,-1,-1,-1,-1,-1}};
    std::array<int,9> effectEnabled_{{-1,-1,-1,-1,-1,-1,-1,-1,-1}};
#ifdef VITALEON_TEST
    int invalidPublishes_=0;
#endif
    int filterInput1_=-1,filterInput2_=-1;
    std::array<int,16> rpnMsb_{},rpnLsb_{};
    std::array<float,16> memberBendRange_{};
    std::vector<int> advancedTargets_;
    void createControls();
    void createBanks();
    void createReadouts();
    void refreshProxies();
    void syncFullControls(bool force=false,bool structural=false);
    void renderBlock(mpc::ProcessContext& ctx);
    void updateDisplays(int frames);
    void handleFullMidi(const mpc::MidiEvent& e);
    void serviceLoop();
    void parkEngine();
    void serviceChanges(bool rebuild);
    void connectRoutes();
    void clearRoutes();
    void warmGraph();
    void scanAssets();
    void scanContent(std::array<std::vector<Asset>,4>& groups,int onlyGroup=0);
    std::string scanBanks(std::array<std::vector<Asset>,4>& groups,int onlyGroup=0);
    static void finishAssets(std::vector<Asset>& list,const char* looseBank);
    void createLibrary();
    void createFilePrograms();
    void refreshLibrary();
    bool libraryChanged(int index,float plain);
    bool formatLibrary(int index,std::string& out);
    int libraryFile(int row)const;
    int libraryPageCount()const;
    void ensureVisibleFiles()const;
    int visibleFileAt(int at)const;
    int visibleCount()const;
    void loadFileIndex(int file);
    void focusLibraryOnFile(int file);
    void pointProgramAtFile(int file);
    int drawRandomFile();
    int presetCategory()const;
    int presetCategoryCount()const;
    std::string presetCategoryName(int category)const;
    void loadPresetCategories();
    bool categoryMatches(int file)const;
    std::string randomEmptyMessage()const;
    void flashRandomPress();
    void flashSavePress();
    // The press flash both LIBRARY one-shots share: publish 0.5, tell the host, end it on time.
    void flashPress(int index,std::atomic<long long>& due);
    void servicePressFlash(int index,std::atomic<long long>& due);
    static std::string textPart(const std::string& text,int part);
    void publishLoadedName();
    void loadSelections();
    void loadPreset(const Json& preset,const std::string& sourceLabel={});
    static std::string cleanMacroName(const std::string& raw,int index);
    void applyMacroNames();
    void restoreAssets(const Json& state,bool tables=true,bool samples=true);
    void loadTable(int oscillator,const Json& table);
    void loadSampleState(const Json& sample,const vitaleon_assets::SampleData* decoded=nullptr);
    void loadCurve(LineGenerator* curve,const Json& data);
    void editLfo();
    void refreshCurveControls();
    void setLoadStatus(int status){
        if(status==1)loadMessage_="Loading...";
        publish(loadStatus_,float(status));
        float marker=status==1?.5f:float(std::hash<std::string>{}(loadMessage_)&0xffffff)/16777216.0f;
        if(loadText_>=0)for(int i=0;i<4;++i)publishNormalised(loadText_+i,marker);
        if(storageAvailable_>=0){std::lock_guard<std::mutex> browser(browserMutex_);browser_.status=loadMessage_;publishBrowser();}
        browserDisplayDirty_.store(true);
    }
    LineGenerator* selectedCurve(){return getBool(curveTarget_)?engine_->getModulationBank().atIndex(getInt(routeSelect_)-1)->modulation_processor->lineMapGenerator():engine_->getLfoSource(getInt(lfoSelect_)-1);}
    void defaultTables();

    // 0.3.54: writing a .vital preset (FullPresetSave.inc). The file describes the
    // sounding state, so it reads the parameters, not the project chunk.
    Json buildVitalPreset(const std::string& name);
    void saveVitalPreset();
    void saveVitalPreset(const std::string& folder);
    void servicePresetSave();
    static std::string vitalPresetFileName(const std::string& loaded);
    void writeVitalPreset(const std::string& path,const std::string& loaded,const std::string& displayTarget);

    void captureAssets();
    Json readAsset(const Asset& asset);
    std::vector<uint8_t> readAssetBytes(const Asset& asset);
    void requestService(bool rebuild=true){if(ready_){if(rebuild)graphRebuild_.store(true);requested_.fetch_add(1,std::memory_order_release);}}
    int addProxyBank(const std::string& title,const std::string& prefix,int count,const std::vector<std::string>& suffixes);
    int addReadout(const std::string& id);
    void publish(int index,float plain){
        // An unset handle is -1; param(-1) is undefined and crashed on ARM.
        if(index<0||index>=numParams()){
#ifdef VITALEON_TEST
            ++invalidPublishes_;
#endif
            return;}
        publishNormalised(index,param(index).toNormalised(plain));}
};

#include "FullControls.inc"
#include "FullAssets.inc"
#include "FullLibrary.inc"
#include "FullTheme.inc"
#include "FullStorage.inc"
#include "FullPresetSave.inc"
#include "FullNavigation.inc"
#include "FullTables.inc"
#include "FullSamples.inc"
#include "FullRuntime.inc"

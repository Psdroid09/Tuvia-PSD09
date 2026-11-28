#include "paf_ui/native_settings.h"
#include <app_settings.h>
#include <psp2/apputil.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/modulemgr.h>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <map>
struct State {
    int loads,instances,initializations,terminations,shows,closes,app_init,closed_calls,command;
    int show_error,libc_loads,module_loads,native_callbacks;bool in_loader,in_button,libc,app_settings,fail_module;
    bool close_requested, missing_page;
    paf::Plugin::InitParam init;
    void (*finish_load)(paf::Plugin*);
    sce::AppSettings::InterfaceCallbacks *callbacks;
    std::map<std::string, int> list_values;
    int changes, last_change;
} state;
constexpr unsigned preference_sizes[] = {8, 13, 6, 3};
paf::Plugin plugin;
paf::ui::Widget native_x;
sce::AppSettings instance;
extern "C" void vt_paf_log(const char*) { assert(!state.in_loader); }
uint64_t fake_clock_us = 1000000;
uint64_t sceKernelGetProcessTimeWide() { return fake_clock_us; }
int sceSysmoduleLoadModuleInternal(SceSysmoduleInternalModuleId) { return 0; }
int sceAppUtilInit(SceAppUtilInitParam*,SceAppUtilBootParam*) { ++state.app_init;return 0; }
void paf::Plugin::LoadAsync(const InitParam &p,void(*cb)(Plugin*),int option) {
    assert(!state.in_button);assert(p.caller_name=="__main__");
    assert(option==LoadUnloadOption_DontLockInputDevice);
    ++state.loads;state.finish_load=cb;state.init=p;
}
paf::Module::Module(const char *path,const char*,int,const void*) {
    assert(!state.in_button);
    if (strstr(path,"/libc.suprx")) { ++state.libc_loads;state.libc=true; }
    else if (strstr(path,"/app_settings.suprx")) {
        assert(state.libc);++state.module_loads;state.app_settings=!state.fail_module;
    } else assert(false);
}
int sceKernelGetModuleList(uint8_t kind,SceUID *ids,SceSize *count) {
    assert(kind==0xff);unsigned n=0;
    if (state.libc) ids[n++]=1;
    if (state.app_settings) ids[n++]=2;
    *count=n;return 0;
}
int sceKernelGetModuleInfo(SceUID id,SceKernelModuleInfo *info) {
    assert(info->size==sizeof *info);
    strcpy(info->module_name,id==1?"SceLibc":"SceAppSettings");
    strcpy(info->path,id==1?"vs0:sys/external/libc.suprx":"vs0:vsh/common/app_settings.suprx");return 0;
}
void sce::AppSettings::PluginSetParamCB(paf::Plugin::InitParam2*) {assert(state.app_settings);++state.native_callbacks;}
void sce::AppSettings::PluginInitCB(paf::Plugin*) {assert(state.app_settings);++state.native_callbacks;}
void sce::AppSettings::PluginStartCB(paf::Plugin*) {assert(state.app_settings);++state.native_callbacks;}
void sce::AppSettings::PluginStopCB(paf::Plugin*) {assert(state.app_settings);++state.native_callbacks;}
void sce::AppSettings::PluginExitCB(paf::Plugin*) {assert(state.app_settings);++state.native_callbacks;}
void paf::Plugin::LoadSync(const InitParam&) { assert(false && "blocking plugin load"); }
int show(sce::AppSettings::InterfaceCallbacks *callbacks) {
    assert(!state.in_button);++state.shows;state.callbacks=callbacks;return state.show_error;
}
void *paf::Plugin::GetInterface(int id) { static sce::AppSettings::Interface api={show};assert(id==1);return &api; }
paf::ui::Widget *paf::Plugin::PageRoot(paf::IDParam id) {
    // Firmware creates a page for the XML setting_list ID. BHBB's page hash
    // must not work here: the old permissive mock hid this device failure.
    if (state.missing_page) return nullptr;
    return id.name == "vitube_options" || id.hash == 0xA135CC2E ? &native_x : nullptr;
}
paf::ui::Widget *paf::ui::Widget::FindChild(paf::IDParam id) {
    return id.hash == 0x8211F03F ? &native_x : nullptr;
}
void paf::ui::Widget::DoEvent(int,paf::ui::Event*) { ++state.closes;state.close_requested=true; }
void finish_close() {
    assert(state.close_requested);state.close_requested=false;
    state.callbacks->onTermCb(0);vt_settings_update();
}
int sce::AppSettings::GetInstance(InitParam &p,AppSettings **out) {
    ++state.instances;assert(state.app_init==1);assert(!p.xml_file->xml.empty());
    const auto &xml = p.xml_file->xml;
    auto check_list = [&xml](const char *id, unsigned expected) {
        auto begin = xml.find(std::string("<list id=\"") + id + "\"");
        assert(begin != std::string::npos);
        auto end = xml.find("</list>", begin);
        assert(end != std::string::npos);
        unsigned count = 0;
        for (auto item = xml.find("<list_item ", begin); item < end; item = xml.find("<list_item ", item + 1)) ++count;
        assert(count == expected);
    };
    for (unsigned i = 1; i <= 16; ++i) {
        char id[24]; snprintf(id, sizeof id, "vt_picker%u", i);
        check_list(id, i);
    }
    for (unsigned row = 0; row < 4; ++row) {
        char id[24]; snprintf(id, sizeof id, "vt_pref%u", row);
        check_list(id, preference_sizes[row]);
    }
    const auto about = xml.find("<setting_list id=\"vitube_about\" title=\"about_title\" style=\"edit\">"
                                "<label id=\"about_message\" title=\"about_body\" style=\"heading\"/>"
                                "</setting_list>");
    assert(about != std::string::npos);
    assert(xml.find("</setting_list>") == xml.find("</setting_list>", about));
    assert(xml.find("<button id=\"action0\"") > about);
    *out=&instance;return 0;
}
int sce::AppSettings::Initialize() { ++state.initializations;return 0; }
int sce::AppSettings::Terminate() { ++state.terminations;return 0; }
int sce::AppSettings::SetInt(const char *key, int value) {
    assert(!state.in_button && !state.in_loader && state.app_settings);
    state.list_values[key] = value;
    return 0;
}
void closed(int command) { ++state.closed_calls;state.command=command; }
void changed(int command) { assert(!state.in_button); ++state.changes; state.last_change = command; }
bool open(const char *title) {
    VtSettingChoice choices[]={{"First",601},{"Second",602}};
    state.in_button=true;
    bool result=vt_settings_open(title,"",choices,2,closed);
    state.in_button=false;return result;
}
bool is_visible(const char *id) {
    bool shown = false;
    state.callbacks->onCheckVisible(id, &shown);
    return shown;
}

void check_picker_menu() {
    const VtSettingChoice choices[] = {{"360p", 601}, {"480p", 602}, {"720p", 603}};
    const VtSettingList list = {"Video quality", choices, 3, 1};
    assert(vt_settings_open("Quality", "", nullptr, 0, closed, &list, 1));
    assert(state.list_values.empty());
    vt_settings_update();
    assert(state.list_values.at("vt_picker3") == 1);
    assert(is_visible("vt_picker3") && !is_visible("vt_picker16") && !is_visible("action0") && !is_visible("vt_pref0"));
    assert(!wcscmp(state.callbacks->onGetStringCb("list_title0"), L"Video quality"));
    assert(!is_visible("vitube_about") && !*state.callbacks->onGetStringCb("about_title"));
    assert(!wcscmp(state.callbacks->onGetStringCb("list_option0_1"), L"480p"));
    assert(!*state.callbacks->onGetStringCb("list_option0_3"));
    state.callbacks->onPressCb("vt_picker3", "3");
    state.callbacks->onPressCb("vt_picker3_0", "0");
    state.callbacks->onPressCb("vt_picker3", "0extra");
    state.callbacks->onPressCb2("vt_picker3", "0");
    vt_settings_update();
    assert(vt_settings_active() && state.closes == 0);
    state.callbacks->onPressCb("vt_picker3", "2");
    vt_settings_update();
    finish_close();
    assert(state.command == 603);

    const VtSettingList only = {"Quality", choices, 1, -1};
    assert(vt_settings_open("Download", "", nullptr, 0, closed, &only, 1));
    vt_settings_update();
    assert(is_visible("vt_picker1") && !is_visible("vt_picker3"));
    assert(state.list_values.at("vt_picker1") == -1);
    state.callbacks->onTermCb(0);
    vt_settings_update();
    assert(state.command == 0 && state.instances == 1);
}

void check_preferences_stay_open() {
    const VtSettingChoice actions[] = {{"Exit", 999}};
    const VtSettingsAbout about = {"About ViTube", "Version\nCredits", 0, 0};
    VtSettingChoice choices[4][16] = {};
    VtSettingList rows[4] = {};
    for (unsigned row = 0; row < 4; ++row) {
        for (unsigned i = 0; i < preference_sizes[row]; ++i)
            choices[row][i] = {"Option", 100 + static_cast<int>(row * 16 + i)};
        rows[row] = {"Setting", choices[row], preference_sizes[row], static_cast<int>(row)};
    }
    rows[3].selected = 1;
    assert(vt_settings_open("Settings", "", actions, 1, closed, rows, 4, changed, &about));
    vt_settings_update();
    assert(state.list_values.at("vt_pref1") == 1 && state.list_values.at("vt_pref2") == 2);
    assert(is_visible("vt_pref0") && is_visible("vt_pref3") && is_visible("action0") && !is_visible("vt_picker13"));
    assert(is_visible("vitube_about") && is_visible("about_message"));
    // Without an unlock the About text gets no tap listener.
    paf::ui::Widget plain;
    state.callbacks->onPostCreateCb("about_message", &plain);
    assert(!plain.event_cb);
    assert(!wcscmp(state.callbacks->onGetStringCb("about_title"), L"About ViTube"));
    assert(!wcscmp(state.callbacks->onGetStringCb("about_body"), L"Version\nCredits"));
    state.callbacks->onPressCb("vitube_about", nullptr);
    state.callbacks->onPressCb2("vitube_about", nullptr);
    vt_settings_update();
    assert(vt_settings_active() && state.shows == 1 && state.closes == 0 && state.closed_calls == 0);
    state.in_button = true;
    state.callbacks->onPressCb("vt_pref1", "12");
    state.callbacks->onPressCb2("vt_pref1", "12");
    state.in_button = false;
    assert(state.changes == 0);
    vt_settings_update();
    assert(state.changes == 1 && state.last_change == 128 && state.closes == 0 && vt_settings_active());
    state.callbacks->onPressCb("vt_pref1", "12");
    state.callbacks->onPressCb("vt_pref2", "5");
    vt_settings_update();
    assert(state.changes == 2 && state.last_change == 137 && state.closes == 0 && vt_settings_active());
    state.callbacks->onPressCb("action0", nullptr);
    vt_settings_update();
    finish_close();
    assert(state.command == 999 && state.instances == 1);
    assert(open("Another menu"));
    vt_settings_update();
    assert(!is_visible("vitube_about") && !*state.callbacks->onGetStringCb("about_title"));
    state.callbacks->onTermCb(0);
    vt_settings_update();

    // Taps on the About text open the Debug menu after its count, counted per visit.
    const VtSettingsAbout unlocking = {"About", "PAF 01.60\nCredits", 3, 312};
    for (int visit = 0; visit < 2; ++visit) {
        assert(vt_settings_open("Settings", "", actions, 1, closed, rows, 4, changed, &unlocking));
        vt_settings_update();
        // On the device the tap reaches the label's fourth ancestor only.
        paf::ui::Widget text, a, b, c, container, outer, other;
        text.parent = &a; a.parent = &b; b.parent = &c; c.parent = &container; container.parent = &outer;
        state.callbacks->onPostCreateCb("about_title", &other);
        state.callbacks->onPostCreateCb("about_message", &text);
        assert(container.event_cb && !text.event_cb && !a.event_cb && !c.event_cb && !outer.event_cb);
        assert(!other.event_cb);
        // Too shallow a tree: no listener anywhere.
        paf::ui::Widget lone, lone_parent;
        lone.parent = &lone_parent;
        state.callbacks->onPostCreateCb("about_message", &lone);
        assert(!lone.event_cb && !lone_parent.event_cb);
        auto tap = [&container]() {
            container.event_cb(paf::ui::Handler::CB_TOUCH_RELEASE, nullptr, nullptr, container.event_cookie);
        };
        fake_clock_us += 1000000;
        tap(); tap();            // two listeners from two visits fire for one tap: counts once
        fake_clock_us += 150000;
        tap();
        vt_settings_update();
        assert(vt_settings_active() && !state.close_requested);
        if (visit == 0) { state.callbacks->onTermCb(0); vt_settings_update(); assert(state.command == 0); continue; }
        fake_clock_us += 150000;
        tap();
        vt_settings_update();
        finish_close();
        assert(state.command == 312);
    }
}
void finish_load(bool valid=true) {
    state.in_loader=true;
    if (valid) {
        paf::Plugin::InitParam2 param;
        state.init.set_param_func(&param);state.init.init_func(&plugin);state.init.start_func(&plugin);
    }
    state.finish_load(valid?&plugin:nullptr);state.in_loader=false;
    vt_settings_update();
}
int main(int argc,char **argv) {
    assert(argc==2);assert(!open("Too early"));assert(state.loads==0);
    assert(strstr(vt_settings_error(),"loading"));
    if (!strcmp(argv[1],"missing_module")) {
        state.fail_module=true;vt_settings_begin(preference_sizes,4);vt_settings_update();
        assert(state.loads==0 && state.instances==0 && !open("Missing module"));return 0;
    }
    vt_settings_begin(preference_sizes,4);vt_settings_begin();
    assert(state.loads==1 && state.instances==0 && state.app_init==1);
    assert(state.libc_loads==1 && state.module_loads==1);
    if (!strcmp(argv[1],"lost_module")) {
        state.app_settings=false;finish_load();
        assert(state.native_callbacks==0 && state.instances==0 && !open("Missing module"));return 0;
    }
    if (!strcmp(argv[1],"load_failure")) {
        finish_load(false);assert(!open("Failed"));assert(!vt_settings_active());return 0;
    }
    finish_load();assert(state.instances==1 && state.initializations==1);
    assert(state.native_callbacks==3);
    if (!strcmp(argv[1], "picker")) { check_picker_menu(); return 0; }
    if (!strcmp(argv[1], "preferences")) { check_preferences_stay_open(); return 0; }
    assert(open("Quality"));assert(vt_settings_active());assert(state.shows==0);
    if (!strcmp(argv[1],"show_failure")) {
        state.show_error=-1;vt_settings_update();
        assert(!vt_settings_active());assert(state.closed_calls==1 && state.command==VT_SETTINGS_FAILED);
        assert(strstr(vt_settings_error(),"displayed"));
        assert(state.terminations==0);return 0;
    }
    vt_settings_update();assert(state.shows==1);
    assert(!wcscmp(state.callbacks->onGetStringCb("title"),L"Quality"));
    bool visible=false;
    state.callbacks->onCheckVisible("action0",&visible);assert(visible);
    state.callbacks->onCheckVisible("action1",&visible);assert(visible);
    for (char id[] = "action2"; id[6] <= '9'; ++id[6]) {
        state.callbacks->onCheckVisible(id,&visible);assert(!visible);
        assert(!*state.callbacks->onGetStringCb(id));
    }
    assert(!wcscmp(state.callbacks->onGetStringCb("action0"), L"First"));
    assert(!wcscmp(state.callbacks->onGetStringCb("action1"), L"Second"));
    assert(state.list_values.empty() && !is_visible("vt_picker2"));
    state.callbacks->onPressCb("action0",nullptr);assert(state.closed_calls==0);
    if (!strcmp(argv[1],"page_not_ready")) {
        state.missing_page=true;vt_settings_update();assert(state.closes==0 && vt_settings_active());
        state.missing_page=false;
    }
    vt_settings_update();assert(vt_settings_active() && state.closed_calls==0);
    // Do not dispatch while the firmware close animation is still running.
    vt_settings_update();assert(state.closes==1);
    finish_close();assert(!vt_settings_active());assert(state.command==601);
    assert(open("Account"));vt_settings_update();
    state.callbacks->onCheckVisible("action1",&visible);assert(visible);
    assert(!wcscmp(state.callbacks->onGetStringCb("action1"), L"Second"));
    state.callbacks->onPressCb2("action1",nullptr);vt_settings_update();finish_close();assert(state.command==602);
    for (int i=0;i<5;++i) {
        assert(open("Cancel"));vt_settings_update();
        state.callbacks->onTermCb(0);vt_settings_update();assert(state.command==0);
    }
    assert(state.loads==1 && state.instances==1 && state.initializations==1);
    assert(state.terminations==0 && state.closed_calls==7);
    assert(open("Cancel before Show"));vt_settings_close();vt_settings_update();
    assert(!vt_settings_active() && state.closed_calls==8 && state.shows==7);
}

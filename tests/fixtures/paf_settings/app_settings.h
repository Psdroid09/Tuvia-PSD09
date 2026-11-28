#pragma once
#include <paf.h>
namespace sce {
struct AppSettings {
    struct Element {};
    struct InterfaceCallbacks {
        void (*onStartPageTransitionCb)(const char*,int32_t);
        void (*onPageActivateCb)(const char*,int32_t);
        void (*onPageDeactivateCb)(const char*,int32_t);
        int32_t (*onCheckVisible)(const char*,bool*);
        int32_t (*onPreCreateCb)(const char*,Element*);
        int32_t (*onPostCreateCb)(const char*,paf::ui::Widget*);
        int32_t (*onPressCb)(const char*,const char*);
        int32_t (*onPressCb2)(const char*,const char*);
        void (*onTermCb)(int32_t);
        wchar_t *(*onGetStringCb)(const char*);
        int32_t (*onGetSurfaceCb)(paf::graph::Surface**,const char*);
    };
    struct Interface { int32_t (*Show)(InterfaceCallbacks*); };
    struct InitParam {
        std::shared_ptr<paf::MemFile> xml_file;
        void *(*alloc_cb)(size_t);void *(*realloc_cb)(void*,size_t);void (*free_cb)(void*);
        int32_t safemem_offset;size_t safemem_size;
    };
    static void PluginSetParamCB(paf::Plugin::InitParam2*);
    static void PluginInitCB(paf::Plugin*);
    static void PluginStartCB(paf::Plugin*);
    static void PluginStopCB(paf::Plugin*);
    static void PluginExitCB(paf::Plugin*);
    static int GetInstance(InitParam&,AppSettings**);
    int Initialize();int Terminate();int SetInt(const char*,int);
};
}

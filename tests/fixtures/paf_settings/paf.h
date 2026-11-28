#pragma once
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
inline void *sce_paf_malloc(size_t n) { return malloc(n); }
inline void *sce_paf_realloc(void *p, size_t n) { return realloc(p,n); }
inline void sce_paf_free(void *p) { free(p); }
namespace paf {
using wstring = std::wstring;
struct IDParam {
    uint32_t hash = 0;
    std::string name;
    IDParam(uint32_t n) : hash(n) {}
    IDParam(const char *s) : name(s) {}
};
namespace graph { struct Surface {}; }
namespace math {
struct v4 {
    float data[4];
    v4(float x,float y,float z=0,float w=0) : data{x,y,z,w} {}
};
}
template <class T> struct intrusive_ptr : std::shared_ptr<T> {
    using std::shared_ptr<T>::shared_ptr;
    void clear() { this->reset(); }
};
namespace common {
inline int Utf8ToUtf16(const char *s, wstring *out) {
    out->assign(s,s+std::char_traits<char>::length(s));return 0;
}
}
struct MemFile {
    std::string xml;
    static std::shared_ptr<MemFile> Open(const void *p,size_t n,int32_t *err) {
        *err=0;auto f=std::make_shared<MemFile>();f->xml.assign((const char*)p,n);return f;
    }
};
namespace ui {
enum { EV_COMMAND=0, EV_TOUCH=0x80 };
struct Event { enum {MODE_DISPATCH,ROUTE_FORWARD}; Event(int,int,int,int,int,int,int,int){} void Consume() {} };
struct Handler { enum { CB_TOUCH_RELEASE = 0x1000C }; };
struct Widget {
    enum { GET_CURRENT=0 };
    math::v4 size{0, 0};
    bool alive = true, active = true;
    void SetActivate(bool value) { active = value; }
    void SetSize(float width, float height, float depth) {
        if (!alive) std::abort();
        size = math::v4(width, height, depth);
    }
    const math::v4 *GetSize(int) const { return &size; }
    wstring text;
    intrusive_ptr<graph::Surface> texture;
    void (*event_cb)(int32_t,Handler*,Event*,void*) = nullptr;
    void *event_cookie = nullptr;
    Widget *FindChild(IDParam);
    void SetString(const wstring &s) { text = s; }
    void SetTexture(const intrusive_ptr<graph::Surface> &s) { texture = s; }
    void SetEventCallback(int32_t, void (*cb)(int32_t,Handler*,Event*,void*),void *cookie) { event_cb = cb; event_cookie = cookie; }
    void AddEventCallback(int32_t type, void (*cb)(int32_t,Handler*,Event*,void*),void *cookie) { SetEventCallback(type, cb, cookie); }
    Widget *parent = nullptr;
    Widget *GetParent() const { return parent; }
    unsigned event_enable = 0;
    void EnableEvent(int32_t enable) { event_enable |= enable; }
    bool IsEnableEvent(uint32_t type) const { return (event_enable & type) != 0; }
    void DoEvent(int,Event*);
};
struct Button { enum { CB_BTN_DECIDE=1 }; };
using ButtonBase = Button;
struct ListView : Widget {
    Widget *headers[4] = {};
    unsigned header_calls = 0;
    void SetSegmentHeader(int segment, Widget *header, bool floating, bool sticky);
};
}
struct Module { explicit Module(const char*,const char* = nullptr,int = 0,const void* = nullptr); };
struct Plugin {
    struct TemplateOpenParam {};
    struct InitParam2 {};
    struct InitParam {
        std::string name,caller_name,resource_file,module_file;int draw_priority;
        void (*set_param_func)(InitParam2*);
        void (*init_func)(Plugin*);void (*start_func)(Plugin*);
        void (*stop_func)(Plugin*);void (*exit_func)(Plugin*);
    };
    enum { LoadUnloadOption_DontLockInputDevice=1 };
    static void LoadAsync(const InitParam&,void(*)(Plugin*),int);
    static void LoadSync(const InitParam&);
    void *GetInterface(int);
    ui::Widget *PageRoot(IDParam);
    int TemplateOpen(ui::Widget *, IDParam, const TemplateOpenParam &);
};
}

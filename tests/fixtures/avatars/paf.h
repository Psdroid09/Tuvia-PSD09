#pragma once
#include <memory>
#include <string>
#include <cstdint>
#include <vector>
enum { SCE_GXM_TEXTURE_FORMAT_A8B8G8R8=1, ImageMode_RGBA8888=4, ImageOrder_Linear=0 };
namespace paf {
template<class T> struct intrusive_ptr : std::shared_ptr<T> {
    using std::shared_ptr<T>::shared_ptr;
    void clear() { this->reset(); }
    intrusive_ptr &operator=(T *value) { this->reset(value);return *this; }
};
struct File { std::string bytes; };
namespace common { template<class T> using SharedPtr = std::shared_ptr<T>; }
struct MemFile : File {
    static std::shared_ptr<MemFile> Open(const void *p,size_t n,int32_t *error) {
        *error=0;auto f=std::make_shared<MemFile>();f->bytes.assign((const char*)p,n);return f;
    }
};
namespace graph {
struct Surface {
    int marker=0;
    std::vector<unsigned char> pixels=std::vector<unsigned char>(64*64*4,255);
    struct LoadOption { int image_order=-1; };
    Surface()=default;
    Surface(int,int,int,int,int,int,int,bool) {}
    int GetRawTextureFormat() const {return SCE_GXM_TEXTURE_FORMAT_A8B8G8R8;}
    int GetWidth() const {return 64;}
    int GetHeight() const {return 64;}
    int GetStride(int) const {return 256;}
    void *Lock(){return pixels.data();}
    void Unlock(){}
    void TexFlush(){}
    static intrusive_ptr<Surface> Load(int,common::SharedPtr<File> file,LoadOption *option=nullptr) {
        if(option && option->image_order!=ImageOrder_Linear) std::abort();
        if(file->bytes=="bad") return {};
        intrusive_ptr<Surface> result(new Surface);result->marker=(unsigned char)file->bytes[0];return result;
    }
};
}
namespace gutil { inline int GetDefaultSurfacePool() { return 0; } }
namespace ui {
struct Widget {
    intrusive_ptr<graph::Surface> texture;
    void SetTexture(const intrusive_ptr<graph::Surface> &value) { texture=value; }
};
}
struct Plugin {
    intrusive_ptr<graph::Surface> GetTexture(const char *) {
        intrusive_ptr<graph::Surface> result(new graph::Surface);result->marker=-1;return result;
    }
};
}

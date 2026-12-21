#include "film.h"
#include <mfapi.h>
#include <mferror.h>
#include <winrt/base.h>
#include <fstream>
#include <utility>
#include <stdexcept>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

using winrt::check_hresult;
static constexpr DWORD stream=static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);

// The sidebar is silent and independent of the battle clock. Give its
// decoder a single MTA owner, with four reusable CPU frames of lookahead.
// Direct2D objects never leave the rendering thread.
struct Film::Sidebar {
    struct Image {
        unsigned number=0,width=0,height=0;
        std::vector<BYTE> pixels;
    };
    std::array<Image,4> frames;
    size_t first=0,count=0;
    std::mutex mutex;
    std::condition_variable ready;
    std::string clipName;
    unsigned seek=0;
    std::uint64_t generation=0;
    bool stopping=false,failed=false,unavailable=false;
    std::thread worker;

    explicit Sidebar(const Catalog& clips):worker([this,clips] {
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            try {run(clips);} catch (...) {winrt::uninit_apartment();throw;}
            winrt::uninit_apartment();
        } catch (...) {
            std::lock_guard lock(mutex);
            unavailable=true;ready.notify_all();
        }
    }) {}
    ~Sidebar() {
        {
            std::lock_guard lock(mutex);
            stopping=true;
        }
        ready.notify_all();
        worker.join();
    }
    void request(const std::string& name,unsigned number=0) {
        std::lock_guard lock(mutex);
        clipName=name;seek=number;first=count=0;failed=false;++generation;
        ready.notify_all();
    }
    void run(const Catalog& clips) {
        Film source(clips);
        std::string current;
        unsigned next=0;
        std::uint64_t seen=0;
        for (;;) {
            std::unique_lock lock(mutex);
            ready.wait(lock,[&]{return stopping || seen!=generation ||
                (!current.empty() && !failed && count<frames.size());});
            if (stopping) return;
            bool reopen=false;
            if (seen!=generation) {
                // A previously decoded frame may now live in a discarded slot.
                reopen=true;
                current=clipName;seen=generation;next=seek;
            }
            lock.unlock();
            if (current.empty()) {source.close();continue;}
            // Neither the reader nor its file access can block the consumer.
            bool ok=(!reopen || source.open(current)) && source.frame(next);
            lock.lock();
            if (stopping) return;
            if (seen!=generation) continue;
            if (!ok) {failed=true;ready.notify_all();continue;}
            auto& image=frames[(first+count)%frames.size()];
            image.number=next;image.width=source.width;image.height=source.height;
            image.pixels.swap(source.pixels);
            ++count;
            next=(next+1)%source.clip.count;
            lock.unlock();
            ready.notify_all();
            source.pixels.resize(size_t(source.width)*source.height*4);
        }
    }
    bool receive(Film& owner,unsigned number,bool wait) {
        std::unique_lock lock(mutex,std::defer_lock);
        if (wait) {
            // Only explicit still captures and verification request a seek.
            lock.lock();
            if (count ? frames[first].number!=number : unsigned(owner.decoded+1)%owner.clip.count!=number) {
                first=count=0;seek=number;++generation;
                ready.notify_all();
            }
            if (!ready.wait_for(lock,std::chrono::seconds(5),[&]{return count || failed || unavailable;}))
                return false;
        } else if (!lock.try_lock()) return false;
        if (failed || unavailable) {owner.sidebarActive=false;return false;}
        if (!count || frames[first].number!=number) return false;
        auto& image=frames[first];
        owner.pixels.swap(image.pixels);
        owner.width=image.width;owner.height=image.height;
        owner.decoded=int(number);owner.dirty=true;
        first=(first+1)%frames.size();--count;
        lock.unlock();
        ready.notify_all();
        return true;
    }
};

Film::Film(const std::filesystem::path& folder) {
    std::ifstream input(folder/L"clips.txt");
    std::string name;
    Clip entry;
    while (input>>name>>entry.count>>entry.num>>entry.den>>entry.event) {
        if (entry.count && entry.num && entry.den && entry.count<10000 &&
            name.find_first_not_of("0123456789_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos) {
            entry.file=folder/L"clips"/(name+".mp4");
            clips.emplace(name,entry);
        }
    }
    initialized=!clips.empty() && SUCCEEDED(MFStartup(MF_VERSION));
}
Film::Film(Catalog entries):clips(std::move(entries)) {
    initialized=!clips.empty() && SUCCEEDED(MFStartup(MF_VERSION));
}
Film::~Film() {
    close();
    sidebar.reset();
    if (initialized) MFShutdown();
}
void Film::close() {
    if (sidebarActive) sidebar->request({});
    sidebarActive=false;
    reader.Reset();
    for (auto& image:bitmaps) image.Reset();
    imageIndex=0;
    decoded=-1;
    dirty=false;
}
bool Film::openSidebar(const std::string& name) {
    close();
    auto it=clips.find(name);
    if (!ready() || it==clips.end()) return false;
    clip=it->second;
    if (!sidebar) {
        try {sidebar=std::make_unique<Sidebar>(clips);}
        catch (const std::system_error&) {return false;}
    }
    sidebarActive=true;
    sidebar->request(name);
    return true;
}
bool Film::advanceSidebar(ULONGLONG now,ULONGLONG& start) {
    if (!sidebarActive) return false;
    auto origin=start;
    auto number=sidebarFrame(now,origin);
    if (int(number)==decoded || !sidebar->receive(*this,number,false)) return false;
    start=origin;
    return true;
}
bool Film::open(const std::string& name) {
    close();
    auto it=clips.find(name);
    if (!ready() || it==clips.end()) return false;
    clip=it->second;
    try {
        ComPtr<IMFAttributes> attributes;
        check_hresult(MFCreateAttributes(&attributes,2));
        check_hresult(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE));
        check_hresult(attributes->SetUINT32(MF_READWRITE_DISABLE_CONVERTERS,FALSE));
        check_hresult(MFCreateSourceReaderFromURL(clip.file.c_str(),attributes.Get(),&reader));
        ComPtr<IMFMediaType> type, actual;
        check_hresult(MFCreateMediaType(&type));
        check_hresult(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
        check_hresult(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32));
        check_hresult(reader->SetCurrentMediaType(stream,nullptr,type.Get()));
        check_hresult(reader->GetCurrentMediaType(stream,&actual));
        check_hresult(MFGetAttributeSize(actual.Get(),MF_MT_FRAME_SIZE,&width,&height));
        if (width>1920 || height>1080 || !width || !height) {close();return false;}
        defaultStride=static_cast<LONG>(MFGetAttributeUINT32(actual.Get(),MF_MT_DEFAULT_STRIDE,width*4));
        pixels.resize(size_t(width)*height*4);
        return frame(0);
    } catch (const winrt::hresult_error&) {close();return false;}
}
void Film::readImage(IMFSample* sample) {
    ComPtr<IMFMediaBuffer> buffer;
    check_hresult(sample->ConvertToContiguousBuffer(&buffer));
    ComPtr<IMF2DBuffer> plane;
    BYTE* start=nullptr;
    LONG stride=0;
    usesPlane=SUCCEEDED(buffer.As(&plane));
    if (usesPlane) {
        check_hresult(plane->Lock2D(&start,&stride));
        HRESULT hr=MFCopyImage(pixels.data(),LONG(width*4),start,stride,width*4,height);
        plane->Unlock2D();
        check_hresult(hr);
    } else {
        DWORD size=0;
        check_hresult(buffer->Lock(&start,nullptr,&size));
        HRESULT hr=E_FAIL;
        stride=defaultStride;
        size_t pitch=static_cast<size_t>(std::abs(static_cast<long long>(stride)));
        if (pitch>=width*4 && size>=pitch*height) {
            if (stride<0) start+=size_t(height-1)*pitch;
            hr=MFCopyImage(pixels.data(),LONG(width*4),start,stride,width*4,height);
        }
        buffer->Unlock();
        check_hresult(hr);
    }
    dirty=true;
}
// The looping phase clips are silent. When a window has stalled or been
// covered, resume on the next available image. Narrated movies keep their clock.
unsigned Film::sidebarFrame(ULONGLONG now,ULONGLONG& start) const {
    unsigned next=unsigned(decoded+1);
    unsigned number=clockFrame(now-start);
    if (number>next) {
        number=next;
        start=now-(1000ull*number*clip.den+clip.num-1)/clip.num;
    }
    if (number==clip.count) {
        start+=(1000ull*clip.count*clip.den+clip.num-1)/clip.num;
        number=0;
    }
    return number;
}
bool Film::frame(unsigned number) {
    if (sidebarActive) return number<clip.count && (int(number)==decoded || sidebar->receive(*this,number,true));
    if (!reader || number>=clip.count) return false;
    try {
        if (int(number)<decoded) {
            PROPVARIANT zero{};
            zero.vt=VT_I8;
            check_hresult(reader->SetCurrentPosition(GUID_NULL,zero));
            decoded=-1;
        }
        while (decoded<int(number)) {
            DWORD flags=0;
            ComPtr<IMFSample> sample;
            check_hresult(reader->ReadSample(stream,0,nullptr,&flags,nullptr,&sample));
            if (flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM)) {close();return false;}
            if (!sample) continue;
            if (++decoded==int(number)) readImage(sample.Get());
        }
        return true;
    } catch (const winrt::hresult_error&) {close();return false;}
}
void Film::draw(ID2D1DeviceContext* ctx, D2D1_RECT_F area) {
    if (!loaded() || decoded<0) return;
    if (dirty && sidebarActive) imageIndex=(imageIndex+1)%bitmaps.size();
    auto& bitmap=bitmaps[imageIndex];
    if (!bitmap) {
        auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
        check_hresult(ctx->CreateBitmap({width,height},pixels.data(),width*4,&properties,&bitmap));
    } else if (dirty) check_hresult(bitmap->CopyFromMemory(nullptr,pixels.data(),width*4));
    dirty=false;
    ctx->DrawBitmap(bitmap.Get(),area,1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
}
void Film::verify(std::ostream& log) {
    if (clips.size()!=236) throw std::runtime_error("Incomplete cinematic index");
    unsigned total=0;
    for (const auto& item:clips) {
        if (!std::filesystem::is_regular_file(item.second.file))
            throw std::runtime_error("Missing clip "+item.first);
        total+=item.second.count;
    }
    for (auto name:{"welcome_London","Draft_D","Attack_C","Fortify_E","zoom_Paris","attack_NewYork_B",
                    "defend_Hamburg_A","hall","drone_London_C","ground_Shanghai_D","win1_Paris_E",
                    "win2_Hamburg_C","win3_London_A","ending_NewYork_B","objective_2","victory_03","defeat_01"}) {
        if (!open(name)) throw std::runtime_error(std::string("Could not open ")+name);
        auto first=pixels;
        if (!frame(clip.count/2) || first==pixels || !frame(clip.count-1))
            throw std::runtime_error(std::string("No motion or truncated ")+name);
    }
    if (!open("Attack_C") || !frame(7)) throw std::runtime_error("Missing phase video");
    ULONGLONG firstTick=100;
    if (sidebarFrame(16000,firstTick)!=8 || !frame(8) ||
        sidebarFrame(16005,firstTick)!=8 || sidebarFrame(16034,firstTick)!=9)
        throw std::runtime_error("Sidebar catch-up after a long pause");
    if (!frame(clip.count-1) || sidebarFrame(37000,firstTick)!=0 || !frame(0) ||
        sidebarFrame(37034,firstTick)!=1) throw std::runtime_error("Sidebar loop changed cadence");
    log<<"Sidebar resumed one frame after a pause and preserved source cadence across a loop.\n";
    if (!open("welcome_London") || !frame(188)) throw std::runtime_error("IRIS orientation test failed");
    if (width!=1920 || height!=1080) throw std::runtime_error("IRIS did not decode at the original resolution");
    log << "IRIS welcome decoded at the original 1920x1080.\n";
    // In the original frame, the lit projector is at the bottom of the image.
    auto luminance=[&](unsigned row){
        std::uint64_t sum=0;
        for (unsigned y=row*height/6;y<(row+1)*height/6;++y)
            for (unsigned x=width/4;x<width/2;++x) {
                auto c=pixels.data()+4*(size_t(y)*width+x);
                sum+=c[0]+c[1]*6+c[2]*3;
            }
        return sum/(10*(width/4)*(height/6));
    };
    log << "IRIS frame 188 upper/lower brightness " << luminance(1) << "/" << luminance(4)
        << ", RGB pitch " << defaultStride << ", 2D buffer " << usesPlane << ".\n";
    if (luminance(4)<luminance(1)+40) throw std::runtime_error("Upside-down cinematic frame");
    if (!open("Attack_C")) throw std::runtime_error("Missing sidebar reference");
    auto first=pixels;
    if (!frame(7)) throw std::runtime_error("Missing sidebar seek reference");
    auto seventh=pixels;
    if (!openSidebar("Draft_D") || !openSidebar("Attack_C") || !frame(7) || pixels!=seventh ||
        !frame(clip.count-1) || !frame(0) || pixels!=first)
        throw std::runtime_error("Queued video changed frames on switch, seek or loop");
    firstTick=37000;
    for (int n=0;n<1500 && !advanceSidebar(37034,firstTick);++n) Sleep(1);
    if (decoded!=1) throw std::runtime_error("Queued video did not advance after looping");
    log<<"Background sidebar decoder matched original frames after clip switch, seek, loop and resume.\n";
    close();
    log << clips.size() << " clips, " << total << " indexed frames. Decoded 17 examples end to end.\n";
}

// Media Foundation's H.264 encoder consumes top-down NV12 frames. Conversion
// runs once per readback and timestamps come from an integer 24 Hz clock.
class HighlightFile {
    ComPtr<IMFSinkWriter> sink;
    DWORD stream=0;
    LONGLONG frames=0;
    fs::path staging,output;
    bool replace=false;
public:
    static constexpr UINT width=1280,height=720,fps=24;
    HighlightFile() {check_hresult(MFStartup(MF_VERSION));}
    HighlightFile(const HighlightFile&)=delete;
    ~HighlightFile() {
        sink.Reset();
        if (!staging.empty()) {std::error_code ec;fs::remove(staging,ec);}
        MFShutdown();
    }
    void open(const fs::path& file) {
        output=file;replace=fs::exists(file);
        GUID id{};
        check_hresult(CoCreateGuid(&id));
        wchar_t token[40]{};
        StringFromGUID2(id,token,int(std::size(token)));
        staging=file.parent_path()/(std::wstring(L"RiskConsole-")+token+L".mp4");
        check_hresult(MFCreateSinkWriterFromURL(staging.c_str(),nullptr,nullptr,&sink));
        auto type=[](REFGUID subtype) {
            ComPtr<IMFMediaType> t;
            check_hresult(MFCreateMediaType(&t));
            check_hresult(t->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
            check_hresult(t->SetGUID(MF_MT_SUBTYPE,subtype));
            check_hresult(t->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));
            check_hresult(MFSetAttributeSize(t.Get(),MF_MT_FRAME_SIZE,width,height));
            check_hresult(MFSetAttributeRatio(t.Get(),MF_MT_FRAME_RATE,fps,1));
            check_hresult(MFSetAttributeRatio(t.Get(),MF_MT_PIXEL_ASPECT_RATIO,1,1));
            check_hresult(t->SetUINT32(MF_MT_YUV_MATRIX,MFVideoTransferMatrix_BT709));
            return t;
        };
        auto encoded=type(MFVideoFormat_H264);
        check_hresult(encoded->SetUINT32(MF_MT_AVG_BITRATE,6500000));
        check_hresult(sink->AddStream(encoded.Get(),&stream));
        auto raw=type(MFVideoFormat_NV12);
        check_hresult(sink->SetInputMediaType(stream,raw.Get(),nullptr));
        check_hresult(sink->BeginWriting());
    }
    void push(const Capture& frame) {
        if (frame.width!=width || frame.height!=height || frame.pixels.size()!=width*height)
            throw std::runtime_error("Unexpected video frame dimensions");
        constexpr unsigned length=width*height*3/2;
        ComPtr<IMFMediaBuffer> buffer;
        check_hresult(MFCreateMemoryBuffer(length,&buffer));
        BYTE* pixels=nullptr;
        check_hresult(buffer->Lock(&pixels,nullptr,nullptr));
        auto uv=pixels+width*height;
        for (unsigned y=0;y<height;y+=2) for (unsigned x=0;x<width;x+=2) {
            int red=0,green=0,blue=0;
            unsigned index=y*width+x;
            for (unsigned i:{index,index+1,index+width,index+width+1}) {
                auto pixel=frame.pixels[i];
                int r=(pixel>>16)&255,g=(pixel>>8)&255,b=pixel&255;
                pixels[i]=BYTE(16+((47*r+157*g+16*b+128)>>8));
                red+=r;green+=g;blue+=b;
            }
            *uv++=BYTE(128+((-26*red-87*green+113*blue+512)>>10));
            *uv++=BYTE(128+((112*red-102*green-10*blue+512)>>10));
        }
        check_hresult(buffer->Unlock());
        check_hresult(buffer->SetCurrentLength(length));
        ComPtr<IMFSample> sample;
        check_hresult(MFCreateSample(&sample));
        check_hresult(sample->AddBuffer(buffer.Get()));
        LONGLONG now=frames*10000000/fps;
        check_hresult(sample->SetSampleTime(now));
        check_hresult(sample->SetSampleDuration((frames+1)*10000000/fps-now));
        check_hresult(sink->WriteSample(stream,sample.Get()));
        ++frames;
    }
    void publish() {
        check_hresult(sink->Finalize());
        sink.Reset();
        if (!frames || !fs::file_size(staging)) throw std::runtime_error("The encoder produced no frames");
        // Only replace an existing file after both confirmation and finalization.
        if (!MoveFileExW(staging.c_str(),output.c_str(),replace?MOVEFILE_REPLACE_EXISTING:0)) winrt::throw_last_error();
        staging.clear();
    }
};

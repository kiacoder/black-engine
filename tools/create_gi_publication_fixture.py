"""Coherent combined update plus native graphics consumer in the same submission."""
from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_update_gpu_tests.cpp").read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b)
rep('#include "black_horizon_gi_update.h"','#include "black_horizon_gi_update.h"\n#include "shaders/black_horizon_gi_publication_sources.h"\n#include "shaders/black_horizon_shadow_sources.h"\n#include <chrono>\n#include <thread>')
rep('static float real(unsigned v){return std::bit_cast<float>(v);}','static float real(unsigned v){return std::bit_cast<float>(v);}\n#include "black_horizon_gi_publication_raster.h"')
rep('h[3]>16+65536*12','h[3]>16+112640*12')
rep('start+count>112640','start!=0||count!=112640')
rep('    GiUpdateScheduleV1 scheduler;',r'''    GiUpdateScheduleV1 scheduler;
    GiPublicationRaster raster;if(!raster.Init(dev))return false;
    std::vector<unsigned char> baseline,pixels;
    unsigned rasterFrames=0,oracleError=0,pollCount=0;double rasterPeak=0;
    auto poll=[&](std::uint64_t fence){
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(dev.CompletedValue()<fence){
            if(std::chrono::steady_clock::now()>=deadline)return false;
            ++pollCount;std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        return true;
    };
    auto drawOnly=[&](std::vector<unsigned char>& image){
        auto cmd=dev.BeginCommandList();if(!cmd)return false;
        bool ok=raster.Record(dev,cmd,slots[scheduler.ActiveSlot()]);
        dev.EndCommandList(cmd);if(!ok)return false;
        auto fence=dev.Submit(cmd);
        if(!fence||!scheduler.MarkRead(fence)||!poll(fence)||!raster.Read(dev,image))return false;
        GpuTimestampResult times[32];dev.CollectGpuTimestamps(times,32);
        return true;
    };
    if(!drawOnly(baseline)||!raster.Oracle(baseline,expected,oracleError)||!raster.Save(baseline,std::string(output)+"_before.ppm"))return false;''')
rep('        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}','''        ok=ok&&raster.Record(dev,cmd,slots[scheduler.ActiveSlot()]);
        dev.EndCommandList(cmd);if(!ok){std::cerr<<dev.LastError();return false;}''')
rep('        if(!dev.WaitForValue(fence))return false;\n        unsigned errors=UINT32_MAX;if(!dev.ReadBuffer(read,0,&errors,4)||!scheduler.Complete(fence,fence,errors==0))return false;','''        if(!scheduler.MarkRead(fence)||!poll(fence)||!raster.Read(dev,pixels)||pixels!=baseline)return false;
        ++rasterFrames;
        unsigned errors=UINT32_MAX;if(!dev.ReadBuffer(read,0,&errors,4)||!scheduler.Complete(fence,dev.CompletedValue(),errors==0))return false;''')
rep('            if(times[i].submissionSerial==fence&&times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1e6;','''            if(times[i].submissionSerial==fence){
                if(times[i].scope==GpuTimestampScope::Compute)ms=times[i].durationNanoseconds/1e6;
                if(times[i].scope==GpuTimestampScope::IndirectDraw)rasterPeak=(std::max)(rasterPeak,times[i].durationNanoseconds/1e6);
            }''')
rep('    if(scheduler.ActiveSlot()!=1||scheduler.PublishedRevision()!=2)return false;','    if(scheduler.ActiveSlot()!=1||scheduler.PublishedRevision()!=2||!drawOnly(pixels)||pixels!=baseline)return false;')
rep('    if(maxError>1e-5)return false;','''    if(maxError>1e-5||!drawOnly(pixels)||!raster.Oracle(pixels,scaledExpected,oracleError)||pixels==baseline||
       !raster.Save(pixels,std::string(output)+"_after.ppm"))return false;
    unsigned changedPixels=0;
    for(unsigned i=0;i<pixels.size();i+=4)if(std::memcmp(pixels.data()+i,baseline.data()+i,3)!=0)++changedPixels;
    std::cout<<"GI_PUBLICATION coherent_samples="<<count<<" old_cache_frames_exact="<<rasterFrames<<" changed_pixels="<<changedPixels
        <<" raster_oracle_max_rgb8="<<oracleError<<" completion_polls="<<pollCount<<" max_raster_ms="<<rasterPeak<<std::endl;
    raster.Destroy(dev);''')
(p/"black_horizon_gi_publication_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")

#pragma once
#include "mesh.h"
#include "black_math.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <vector>
namespace black::mesh {
// Lossless contiguous source triangle ranges. No LOD simplification or
// camera visibility is involved. Kept separate from the streamed atlas ABI.
struct ShadowSourceRangeV1 {
    std::uint32_t firstIndex=0,indexCount=0;
    std::array<float,3> lo{},hi{};
};
inline bool ShadowSourceRangeOutsideV1(const ShadowSourceRangeV1& r,
    const math::Mat4& m) noexcept {
    // The exact matrix uploaded to the depth VS is affine. If not, retain.
    if(m.at(0,3)!=0||m.at(1,3)!=0||m.at(2,3)!=0||m.at(3,3)!=1)return false;
    for(unsigned axis=0;axis<2;++axis){
        double lo=m.at(3,axis),hi=lo,mag=std::abs(lo);
        for(unsigned j=0;j<3;++j){
            const double a=double(r.lo[j])*m.at(j,axis),b=double(r.hi[j])*m.at(j,axis);
            lo+=(std::min)(a,b);hi+=(std::max)(a,b);
            mag+=(std::max)(std::abs(a),std::abs(b));
        }
        // Retain near-border ranges: conservative FP32 arithmetic allowance
        // plus one raster pixel in a 132-texel guarded page.
        const double pad=2.0/132.0+32.0*std::numeric_limits<float>::epsilon()*mag;
        if(std::isfinite(lo)&&std::isfinite(hi)&&std::isfinite(pad)&&mag<(std::numeric_limits<float>::max)()/4.0&&
           (lo>1.0+pad||hi< -1.0-pad))return true;
    }
    return false;
}
inline bool BuildShadowSourceRangesV1(const MeshData& mesh,std::vector<ShadowSourceRangeV1>& out){
    if(mesh.indices.empty()||mesh.indices.size()%3||mesh.indices.size()>UINT32_MAX)return false;
    std::vector<ShadowSourceRangeV1> next;
    try {
        next.reserve((mesh.indices.size()+191)/192);
        for(std::size_t first=0;first<mesh.indices.size();first+=192){
            ShadowSourceRangeV1 r{};r.firstIndex=static_cast<std::uint32_t>(first);
            r.indexCount=static_cast<std::uint32_t>((std::min)(std::size_t(192),mesh.indices.size()-first));
            for(unsigned i=0;i<r.indexCount;++i){
                const auto id=mesh.indices[first+i];if(id>=mesh.vertices.size())return false;
                for(unsigned a=0;a<3;++a){
                    const float v=mesh.vertices[id].position[a];if(!std::isfinite(v))return false;
                    r.lo[a]=i?(std::min)(r.lo[a],v):v;r.hi[a]=i?(std::max)(r.hi[a],v):v;
                }
            }
            next.push_back(r);
        }
    }catch(const std::bad_alloc&){return false;}
    out.swap(next);return true;
}

// A compact preorder 8-way tree over the original contiguous source ranges.
// A subtree always represents one contiguous source-index interval.
struct ShadowSourceNodeV1 {
    ShadowSourceRangeV1 bounds;
    std::uint32_t escape=0,leafCount=0;
};
struct ShadowSourceRangesV1 {
    std::vector<ShadowSourceRangeV1> ranges;
    std::vector<ShadowSourceNodeV1> nodes;
};
enum class ShadowSourceClassV1 {Intersect,Inside,Outside};
inline ShadowSourceClassV1 ClassifyShadowSourceRangeV1(const ShadowSourceRangeV1& r,const math::Mat4& m) noexcept {
    using C=ShadowSourceClassV1;
    if(m.at(0,3)!=0||m.at(1,3)!=0||m.at(2,3)!=0||m.at(3,3)!=1)return C::Intersect;
    bool inside=true;
    for(unsigned axis=0;axis<2;++axis){
        double lo=m.at(3,axis),hi=lo,mag=std::abs(lo);
        for(unsigned j=0;j<3;++j){
            const double a=double(r.lo[j])*m.at(j,axis),b=double(r.hi[j])*m.at(j,axis);
            lo+=(std::min)(a,b);hi+=(std::max)(a,b);
            mag+=(std::max)(std::abs(a),std::abs(b));
        }
        const double pad=2.0/132.0+32.0*std::numeric_limits<float>::epsilon()*mag;
        const bool valid=std::isfinite(lo)&&std::isfinite(hi)&&std::isfinite(pad)&&mag<(std::numeric_limits<float>::max)()/4.0;
        if(valid&&(lo>1.0+pad||hi< -1.0-pad))return C::Outside;
        inside&=valid&&lo>= -1.0+pad&&hi<=1.0-pad;
    }
    return inside?C::Inside:C::Intersect;
}
inline bool BuildShadowSourceHierarchyV1(const std::vector<ShadowSourceRangeV1>& ranges,
    std::vector<ShadowSourceNodeV1>& out){
    if(ranges.empty()||ranges.size()>UINT32_MAX/2)return false;
    std::uint64_t endIndex=0;
    for(const auto& r:ranges){
        if(r.firstIndex!=endIndex||!r.indexCount||r.indexCount>192||r.indexCount%3)return false;
        endIndex+=r.indexCount;if(endIndex>UINT32_MAX)return false;
        for(unsigned a=0;a<3;++a)if(!std::isfinite(r.lo[a])||!std::isfinite(r.hi[a])||r.lo[a]>r.hi[a])return false;
    }
    std::vector<ShadowSourceNodeV1> next;
    try{
        next.reserve(ranges.size()*2);
        const auto build=[&](auto&& self,std::size_t begin,std::size_t end)->void{
            const auto id=next.size();
            ShadowSourceNodeV1 n{};n.bounds=ranges[begin];
            n.leafCount=static_cast<std::uint32_t>(end-begin);
            for(std::size_t j=begin+1;j<end;++j){
                n.bounds.indexCount+=ranges[j].indexCount;
                for(unsigned a=0;a<3;++a){
                    n.bounds.lo[a]=(std::min)(n.bounds.lo[a],ranges[j].lo[a]);
                    n.bounds.hi[a]=(std::max)(n.bounds.hi[a],ranges[j].hi[a]);
                }
            }
            next.push_back(n);
            if(end-begin>1){
                const auto step=(end-begin+7)/8;
                for(auto i=begin;i<end;i+=step)self(self,i,(std::min)(i+step,end));
            }
            next[id].escape=static_cast<std::uint32_t>(next.size());
        };
        build(build,0,ranges.size());
    }catch(const std::bad_alloc&){return false;}
    out.swap(next);return true;
}
struct ShadowSourceTraversalV1 {
    std::uint64_t boundsTests=0,bulkRejected=0,bulkAccepted=0,adaptiveFlatLeaves=0;
};
// Visitor receives source-ordered contiguous intervals; no allocation or
// recursion at draw time. Every leaf is represented once, including partial
// final ranges. Conservative inside/outside proof is identical to flat policy.
template<class Visitor>
bool VisitShadowSourceHierarchyV1(const std::vector<ShadowSourceNodeV1>& nodes,
    const math::Mat4& m,ShadowSourceTraversalV1& stats,Visitor&& visitor){
    for(std::uint32_t i=0;i<nodes.size();){
        const auto& n=nodes[i];
        ++stats.boundsTests;
        const auto classification=ClassifyShadowSourceRangeV1(n.bounds,m);
        const bool outside=classification==ShadowSourceClassV1::Outside;
        if(outside||n.leafCount==1){
            if(outside&&n.leafCount>1)stats.bulkRejected+=n.leafCount;
            if(!visitor(n.bounds,n.leafCount,outside))return false;
            i=n.escape;
        }else if(classification==ShadowSourceClassV1::Inside){
            stats.bulkAccepted+=n.leafCount;
            if(!visitor(n.bounds,n.leafCount,false))return false;
            i=n.escape;
        }else ++i;
    }
    return true;
}

// Spend at most ceil(N/16) extra internal classifications, plus credit
// earned by bulk decisions. If no credit remains, flatten the subtree.
// Every classification either resolves one leaf, consumes one credit,
// or resolves L leaves and earns L-1 credits. Therefore total tests are
// bounded by N+ceil(N/16), regardless of spatial overlap.
template<class Visitor>
bool VisitShadowSourceAdaptiveV1(const ShadowSourceRangesV1& source,
    const math::Mat4& m,ShadowSourceTraversalV1& stats,Visitor&& visitor){
    const auto& ranges=source.ranges;const auto& nodes=source.nodes;
    if(ranges.empty()||nodes.empty())return false;
    std::uint64_t credit=(ranges.size()+15)/16;
    std::size_t leaf=0;
    const bool affine=m.at(0,3)==0&&m.at(1,3)==0&&m.at(2,3)==0&&m.at(3,3)==1;
    for(std::uint32_t i=0;i<nodes.size();){
        const auto& n=nodes[i];
        if(n.leafCount>1&&(!credit||!affine)){
            stats.adaptiveFlatLeaves+=n.leafCount;
            for(unsigned j=0;j<n.leafCount;++j){
                const auto& r=ranges[leaf++];
                ++stats.boundsTests;
                if(!visitor(r,1,ShadowSourceRangeOutsideV1(r,m)))return false;
            }
            i=n.escape;continue;
        }
        ++stats.boundsTests;
        const auto c=ClassifyShadowSourceRangeV1(n.bounds,m);
        const bool outside=c==ShadowSourceClassV1::Outside;
        if(n.leafCount==1||c!=ShadowSourceClassV1::Intersect){
            if(n.leafCount>1){
                credit+=n.leafCount-1;
                if(outside)stats.bulkRejected+=n.leafCount;
                else stats.bulkAccepted+=n.leafCount;
            }
            if(!visitor(n.bounds,n.leafCount,outside))return false;
            leaf+=n.leafCount;i=n.escape;
        }else{--credit;++i;}
    }
    return leaf==ranges.size();
}

// Envelope needs only first and last potentially visible ranges. Search
// the immutable preorder tree from either end; interior ranges need no
// classification because they will be submitted anyway. Same guarded
// classifier as the full traversal; no camera-space culling or LOD.
inline bool FindShadowSourceEnvelopeV1(const ShadowSourceRangesV1& source,
    const math::Mat4& m,std::uint32_t& first,std::uint32_t& count,
    ShadowSourceTraversalV1& stats) noexcept {
    const auto& nodes=source.nodes;
    if(nodes.empty()||source.ranges.empty()||nodes.front().escape!=nodes.size())return false;
    first=0;count=0;
    if(m.at(0,3)!=0||m.at(1,3)!=0||m.at(2,3)!=0||m.at(3,3)!=1){
        count=nodes.front().bounds.indexCount;return true;
    }
    const auto search=[&](auto&& self,std::uint32_t id,bool reverse,std::uint32_t& edge)->bool{
        const auto& n=nodes[id];++stats.boundsTests;
        const auto c=ClassifyShadowSourceRangeV1(n.bounds,m);
        if(c==ShadowSourceClassV1::Outside)return false;
        if(n.leafCount==1||c==ShadowSourceClassV1::Inside){
            edge=n.bounds.firstIndex+(reverse?n.bounds.indexCount:0);return true;
        }
        if(!reverse){
            for(auto i=id+1;i<n.escape;i=nodes[i].escape)
                if(self(self,i,false,edge))return true;
        }else{
            std::array<std::uint32_t,8> children{};unsigned size=0;
            for(auto i=id+1;i<n.escape;i=nodes[i].escape)children[size++]=i;
            while(size)if(self(self,children[--size],true,edge))return true;
        }
        return false;
    };
    if(!search(search,0,false,first))return true;
    std::uint32_t last=0;
    if(!search(search,0,true,last)||last<=first)return false;
    count=last-first;return true;
}

// Cache the affine projection once per caster/page. Range bounds are
// finite, ordered and validated by the hierarchy builder. Double products
// of finite float operands cannot overflow double. Preserve the original
// accumulation order and FP32 guard; invalid projections fail open.
struct ShadowEnvelopeProjectionV1 {
    std::array<std::array<double,3>,2> coefficients{};
    std::array<double,2> translation{};
    bool valid=false;
    explicit ShadowEnvelopeProjectionV1(const math::Mat4& m) noexcept {
        valid=m.at(0,3)==0&&m.at(1,3)==0&&m.at(2,3)==0&&m.at(3,3)==1;
        for(unsigned a=0;a<2;++a){
            translation[a]=m.at(3,a);valid&=std::isfinite(translation[a]);
            for(unsigned j=0;j<3;++j){
                coefficients[a][j]=m.at(j,a);valid&=std::isfinite(coefficients[a][j]);
            }
        }
    }
    ShadowSourceClassV1 Classify(const ShadowSourceRangeV1& r) const noexcept {
        using C=ShadowSourceClassV1;
        if(!valid)return C::Intersect;
        bool inside=true;
        for(unsigned axis=0;axis<2;++axis){
            double lo=translation[axis],hi=lo,mag=std::abs(lo);
            for(unsigned j=0;j<3;++j){
                const double a=double(r.lo[j])*coefficients[axis][j];
                const double b=double(r.hi[j])*coefficients[axis][j];
                lo+=(std::min)(a,b);hi+=(std::max)(a,b);
                mag+=(std::max)(std::abs(a),std::abs(b));
            }
            const double pad=2.0/132.0+32.0*std::numeric_limits<float>::epsilon()*mag;
            const bool safe=mag<(std::numeric_limits<float>::max)()/4.0;
            if(safe&&(lo>1.0+pad||hi< -1.0-pad))return C::Outside;
            inside&=safe&&lo>= -1.0+pad&&hi<=1.0-pad;
        }
        return inside?C::Inside:C::Intersect;
    }
};
// Root fast path plus direct source-edge checks. If an endpoint leaf is
// retained, no hierarchy traversal is necessary for that side.
inline bool FindShadowSourcePreparedEnvelopeV1(const ShadowSourceRangesV1& source,
    const math::Mat4& m,std::uint32_t& first,std::uint32_t& count,
    ShadowSourceTraversalV1& stats) noexcept {
    using C=ShadowSourceClassV1;
    const auto& nodes=source.nodes;const auto& ranges=source.ranges;
    if(nodes.empty()||ranges.empty()||nodes.front().escape!=nodes.size())return false;
    first=0;count=0;
    const ShadowEnvelopeProjectionV1 projection(m);
    // Nonfinite affine matrices retain original per-axis semantics.
    if(!projection.valid)return FindShadowSourceEnvelopeV1(source,m,first,count,stats);
    const auto classify=[&](const auto& r){++stats.boundsTests;return projection.Classify(r);};
    const auto root=classify(nodes.front().bounds);
    if(root==C::Outside)return true;
    if(root==C::Inside||nodes.front().leafCount==1){count=nodes.front().bounds.indexCount;return true;}
    const auto search=[&](auto&& self,std::uint32_t id,bool reverse,std::uint32_t& edge,C c)->bool{
        const auto& n=nodes[id];
        if(c==C::Outside)return false;
        if(n.leafCount==1||c==C::Inside){
            edge=n.bounds.firstIndex+(reverse?n.bounds.indexCount:0);return true;
        }
        if(!reverse){
            for(auto i=id+1;i<n.escape;i=nodes[i].escape)
                if(self(self,i,false,edge,classify(nodes[i].bounds)))return true;
        }else{
            std::array<std::uint32_t,8> children{};unsigned size=0;
            for(auto i=id+1;i<n.escape;i=nodes[i].escape)children[size++]=i;
            while(size){const auto i=children[--size];if(self(self,i,true,edge,classify(nodes[i].bounds)))return true;}
        }
        return false;
    };
    if(classify(ranges.front())==C::Outside&&!search(search,0,false,first,root))return true;
    std::uint32_t last=nodes.front().bounds.indexCount;
    if(classify(ranges.back())==C::Outside&&!search(search,0,true,last,root))return false;
    if(last<=first)return false;
    count=last-first;return true;
}

// LS007: conservative homogeneous clip rejection for perspective shadow
// faces. Test the original uploaded FP32 transform, before division by W.
// Error allowance is based on the separate clip-component magnitudes, not
// their potentially cancelled difference. Border/invalid values retain.
inline bool PointShadowSourceOutsideV1(const ShadowSourceRangeV1& r,
    const math::Mat4& m) noexcept {
    double lo[4]{},hi[4]{},mag[4]{};
    for(unsigned axis=0;axis<4;++axis){
        lo[axis]=hi[axis]=m.at(3,axis);mag[axis]=std::abs(lo[axis]);
        for(unsigned j=0;j<3;++j){
            if(!std::isfinite(r.lo[j])||!std::isfinite(r.hi[j])||r.lo[j]>r.hi[j])return false;
            const double a=double(r.lo[j])*m.at(j,axis),b=double(r.hi[j])*m.at(j,axis);
            if(!std::isfinite(a)||!std::isfinite(b))return false;
            lo[axis]+=(std::min)(a,b);hi[axis]+=(std::max)(a,b);
            mag[axis]+=(std::max)(std::abs(a),std::abs(b));
        }
        if(!std::isfinite(mag[axis])||mag[axis]>(std::numeric_limits<float>::max)()/8.0)return false;
    }
    // Correlated interval of each homogeneous half-space: W±X,W±Y,Z,W-Z.
    constexpr int planes[6][4]={{1,0,0,1},{-1,0,0,1},{0,1,0,1},{0,-1,0,1},{0,0,1,0},{0,0,-1,1}};
    for(unsigned k=0;k<6;++k){
        const auto& p=planes[k];double upper=0,scale=0;
        for(unsigned j=0;j<4;++j){upper+=p[j]*double(m.at(3,j));scale+=std::abs(p[j])*mag[j];}
        for(unsigned i=0;i<3;++i){
            double c=0;for(unsigned j=0;j<4;++j)c+=p[j]*double(m.at(i,j));
            upper+=(std::max)(c*r.lo[i],c*r.hi[i]);
        }
        // At least one raster pixel of XY slack for the 260-texel tile,
        // plus a conservative allowance for FP32 matrix products.
        const double pad=64.0*std::numeric_limits<float>::epsilon()*scale+
            (k<4?2.0/260.0*(std::max)(std::abs(lo[3]),std::abs(hi[3])):0.0)+1.e-12;
        if(std::isfinite(upper)&&std::isfinite(pad)&&upper < -pad)return true;
    }
    return false;
}
// One contiguous envelope, no additional draw calls, no index mutation.
// Trusted builder output; source interval must correspond to active indices.
inline bool FindPointShadowSourceEnvelopeV1(const ShadowSourceRangesV1& source,
    const math::Mat4& m,std::uint32_t& first,std::uint32_t& count,
    std::uint64_t& tests) noexcept {
    if(source.ranges.empty())return false;
    const auto& ranges=source.ranges;
    std::size_t a=0,b=ranges.size();
    while(a<b){++tests;if(!PointShadowSourceOutsideV1(ranges[a],m))break;++a;}
    if(a==b){first=0;count=0;return true;}
    while(b>a+1){++tests;if(!PointShadowSourceOutsideV1(ranges[b-1],m))break;--b;}
    first=ranges[a].firstIndex;
    count=ranges[b-1].firstIndex+ranges[b-1].indexCount-first;return true;
}

// Stream ordered retained intervals into contiguous draws. A gap consists
// solely of ranges already proven outside this page's guarded XY clip.
// Reintroduce at most 64 triangles per gap and floor(T/16) per caster/page.
// Leading/trailing rejected ranges are never emitted. Zero budget is exact
// adjacent-only merging. No temporary index buffers or draw-time allocation.
struct ShadowSourceDrawBatchV1 {
    std::uint32_t first=0,count=0;
    std::uint64_t creditIndices=0,bridgedIndices=0,bridgedGaps=0;
    explicit ShadowSourceDrawBatchV1(std::uint32_t totalIndices,bool bridge) noexcept
        :creditIndices(bridge?std::uint64_t(totalIndices/3/16)*3:0){}
    template<class Emit> bool Flush(Emit&& emit){
        if(!count)return true;
        if(!emit(first,count))return false;
        count=0;return true;
    }
    template<class Emit> bool Add(std::uint32_t start,std::uint32_t size,Emit&& emit){
        if(!size||start%3||size%3||std::uint64_t(start)+size>UINT32_MAX)return false;
        if(count){
            const auto end=std::uint64_t(first)+count;
            if(start<end)return false;
            const auto gap=start-end;
            if(gap<=192&&gap<=creditIndices){
                if(gap){creditIndices-=gap;bridgedIndices+=gap;++bridgedGaps;}
                count=static_cast<std::uint32_t>(std::uint64_t(start)+size-first);return true;
            }
            if(!Flush(emit))return false;
        }
        first=start;count=size;return true;
    }
};
}

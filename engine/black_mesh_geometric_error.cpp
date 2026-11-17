#include "black_mesh_geometric_error.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace black::mesh {
namespace {

struct Point3 {
    double x=0.0,y=0.0,z=0.0;
};

Point3 Position(const MeshVertex& vertex) {
    return {vertex.position[0],vertex.position[1],vertex.position[2]};
}
Point3 Add(Point3 a,Point3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Point3 Sub(Point3 a,Point3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Point3 Mul(Point3 a,double s) { return {a.x*s,a.y*s,a.z*s}; }
double Dot(Point3 a,Point3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
double LengthSquared(Point3 a) { return Dot(a,a); }
double Distance(Point3 a,Point3 b) { return std::sqrt(LengthSquared(Sub(a,b))); }
Point3 Midpoint(Point3 a,Point3 b) { return Mul(Add(a,b),0.5); }

double PointTriangleDistanceSquared(Point3 p,Point3 a,Point3 b,Point3 c) {
    const Point3 ab=Sub(b,a),ac=Sub(c,a),ap=Sub(p,a);
    const double d1=Dot(ab,ap),d2=Dot(ac,ap);
    if(d1<=0.0 && d2<=0.0) return LengthSquared(ap);
    const Point3 bp=Sub(p,b);
    const double d3=Dot(ab,bp),d4=Dot(ac,bp);
    if(d3>=0.0 && d4<=d3) return LengthSquared(bp);
    const double vc=d1*d4-d3*d2;
    if(vc<=0.0 && d1>=0.0 && d3<=0.0) {
        const double v=d1/(d1-d3);
        return LengthSquared(Sub(p,Add(a,Mul(ab,v))));
    }
    const Point3 cp=Sub(p,c);
    const double d5=Dot(ab,cp),d6=Dot(ac,cp);
    if(d6>=0.0 && d5<=d6) return LengthSquared(cp);
    const double vb=d5*d2-d1*d6;
    if(vb<=0.0 && d2>=0.0 && d6<=0.0) {
        const double w=d2/(d2-d6);
        return LengthSquared(Sub(p,Add(a,Mul(ac,w))));
    }
    const double va=d3*d6-d5*d4;
    if(va<=0.0 && (d4-d3)>=0.0 && (d5-d6)>=0.0) {
        const double w=(d4-d3)/((d4-d3)+(d5-d6));
        return LengthSquared(Sub(p,Add(b,Mul(Sub(c,b),w))));
    }
    const double denom=1.0/(va+vb+vc),v=vb*denom,w=vc*denom;
    return LengthSquared(Sub(p,Add(a,Add(Mul(ab,v),Mul(ac,w)))));
}

GeometricErrorStatus ValidateMesh(const MeshData& mesh,const GeometricErrorOptions& options) {
    if(mesh.indices.empty()) return GeometricErrorStatus::emptyMesh;
    if(mesh.indices.size()%3!=0) return GeometricErrorStatus::incompleteTriangleList;
    if(mesh.indices.size()/3>options.maximumTrianglesPerMesh)
        return GeometricErrorStatus::tooManyTriangles;
    for(const auto& vertex:mesh.vertices) {
        for(float value:vertex.position)
            if(!std::isfinite(value)) return GeometricErrorStatus::nonFinitePosition;
    }
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto ia=mesh.indices[i],ib=mesh.indices[i+1],ic=mesh.indices[i+2];
        if(ia>=mesh.vertices.size() || ib>=mesh.vertices.size() || ic>=mesh.vertices.size())
            return GeometricErrorStatus::indexOutOfRange;
        const Point3 a=Position(mesh.vertices[ia]),b=Position(mesh.vertices[ib]),c=Position(mesh.vertices[ic]);
        const Point3 n={ (b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y),
                         (b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z),
                         (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x) };
        if(!(LengthSquared(n)>0.0) || !std::isfinite(LengthSquared(n)))
            return GeometricErrorStatus::degenerateTriangle;
    }
    return GeometricErrorStatus::none;
}

struct Triangle3 {
    Point3 a,b,c;
    Point3 minimum,maximum,centroid;
    std::uint32_t originalIndex=0;
};

struct BvhNode {
    Point3 minimum,maximum;
    std::uint32_t begin=0,count=0;
    std::uint32_t left=std::numeric_limits<std::uint32_t>::max();
    std::uint32_t right=std::numeric_limits<std::uint32_t>::max();

    bool IsLeaf() const noexcept { return count!=0; }
};

struct TriangleCache {
    std::vector<Triangle3> triangles;
    std::vector<std::uint32_t> order;
    std::vector<BvhNode> nodes;
};

Point3 MinPoint(Point3 a,Point3 b) {
    return {(std::min)(a.x,b.x),(std::min)(a.y,b.y),(std::min)(a.z,b.z)};
}

Point3 MaxPoint(Point3 a,Point3 b) {
    return {(std::max)(a.x,b.x),(std::max)(a.y,b.y),(std::max)(a.z,b.z)};
}

double DistanceToAabbSquared(Point3 p,Point3 minimum,Point3 maximum) {
    const auto axisDistance=[](double value,double lo,double hi) {
        if(value<lo) return lo-value;
        if(value>hi) return value-hi;
        return 0.0;
    };
    const double dx=axisDistance(p.x,minimum.x,maximum.x);
    const double dy=axisDistance(p.y,minimum.y,maximum.y);
    const double dz=axisDistance(p.z,minimum.z,maximum.z);
    return dx*dx+dy*dy+dz*dz;
}

TriangleCache BuildTriangleCache(const MeshData& mesh) {
    TriangleCache cache;
    cache.triangles.reserve(mesh.indices.size()/3);
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const Point3 a=Position(mesh.vertices[mesh.indices[i]]);
        const Point3 b=Position(mesh.vertices[mesh.indices[i+1]]);
        const Point3 c=Position(mesh.vertices[mesh.indices[i+2]]);
        const Point3 minimum=MinPoint(a,MinPoint(b,c));
        const Point3 maximum=MaxPoint(a,MaxPoint(b,c));
        cache.triangles.push_back({
            a,b,c,minimum,maximum,
            Mul(Add(Add(a,b),c),1.0/3.0),
            static_cast<std::uint32_t>(i/3)});
    }

    cache.order.resize(cache.triangles.size());
    for(std::uint32_t i=0;i<cache.order.size();++i) cache.order[i]=i;
    cache.nodes.reserve(cache.triangles.empty()?0:cache.triangles.size()*2-1);

    const auto buildNode=[&](auto&& self,std::uint32_t begin,std::uint32_t end)->std::uint32_t {
        Point3 minimum{
            std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::infinity()};
        Point3 maximum{
            -std::numeric_limits<double>::infinity(),
            -std::numeric_limits<double>::infinity(),
            -std::numeric_limits<double>::infinity()};
        Point3 centroidMinimum=minimum;
        Point3 centroidMaximum=maximum;
        for(std::uint32_t i=begin;i<end;++i) {
            const auto& triangle=cache.triangles[cache.order[i]];
            minimum=MinPoint(minimum,triangle.minimum);
            maximum=MaxPoint(maximum,triangle.maximum);
            centroidMinimum=MinPoint(centroidMinimum,triangle.centroid);
            centroidMaximum=MaxPoint(centroidMaximum,triangle.centroid);
        }

        const auto nodeIndex=static_cast<std::uint32_t>(cache.nodes.size());
        cache.nodes.push_back({minimum,maximum,begin,end-begin});
        if(end-begin<=8) return nodeIndex;

        const Point3 extent=Sub(centroidMaximum,centroidMinimum);
        int axis=0;
        if(extent.y>extent.x) axis=1;
        if((axis==0?extent.x:extent.y)<extent.z) axis=2;
        const auto coordinate=[&](std::uint32_t triangleIndex) {
            const auto& c=cache.triangles[triangleIndex].centroid;
            return axis==0?c.x:(axis==1?c.y:c.z);
        };
        std::stable_sort(cache.order.begin()+begin,cache.order.begin()+end,
            [&](std::uint32_t a,std::uint32_t b) {
                const double ca=coordinate(a),cb=coordinate(b);
                if(ca!=cb) return ca<cb;
                return cache.triangles[a].originalIndex<cache.triangles[b].originalIndex;
            });

        const auto middle=begin+(end-begin)/2;
        const auto left=self(self,begin,middle);
        const auto right=self(self,middle,end);
        cache.nodes[nodeIndex].count=0;
        cache.nodes[nodeIndex].left=left;
        cache.nodes[nodeIndex].right=right;
        return nodeIndex;
    };

    if(!cache.order.empty()) buildNode(buildNode,0,static_cast<std::uint32_t>(cache.order.size()));
    return cache;
}

double DistanceToMesh(Point3 point,const TriangleCache& cache,std::uint64_t& tests) {
    double nearest=std::numeric_limits<double>::infinity();
    if(cache.nodes.empty()) return std::sqrt(nearest);

    std::vector<std::uint32_t> stack;
    stack.reserve(32);
    stack.push_back(0);
    while(!stack.empty()) {
        const auto nodeIndex=stack.back();
        stack.pop_back();
        const auto& node=cache.nodes[nodeIndex];
        if(DistanceToAabbSquared(point,node.minimum,node.maximum)>=nearest) continue;

        if(node.IsLeaf()) {
            for(std::uint32_t i=node.begin;i<node.begin+node.count;++i) {
                const auto& triangle=cache.triangles[cache.order[i]];
                if(DistanceToAabbSquared(point,triangle.minimum,triangle.maximum)>=nearest) continue;
                nearest=(std::min)(nearest,PointTriangleDistanceSquared(
                    point,triangle.a,triangle.b,triangle.c));
                ++tests;
            }
            continue;
        }

        const auto& left=cache.nodes[node.left];
        const auto& right=cache.nodes[node.right];
        const double leftDistance=DistanceToAabbSquared(point,left.minimum,left.maximum);
        const double rightDistance=DistanceToAabbSquared(point,right.minimum,right.maximum);
        if(leftDistance<=rightDistance) {
            if(rightDistance<nearest) stack.push_back(node.right);
            if(leftDistance<nearest) stack.push_back(node.left);
        } else {
            if(leftDistance<nearest) stack.push_back(node.left);
            if(rightDistance<nearest) stack.push_back(node.right);
        }
    }
    return std::sqrt(nearest);
}

struct DirectedResult {
    double sampledMaximum=0.0;
    double coveringDiameter=0.0;
};

DirectedResult EvaluateDirection(const MeshData& source,const MeshData& target,
                                 std::uint32_t depth,std::uint64_t& tests) {
    DirectedResult result;
    const auto targetTriangles = BuildTriangleCache(target);
    std::vector<Point3> samples;
    const auto leafTrianglesPerSource = std::uint64_t{1} << (2 * depth);
    const auto maximumSampleCount =
        static_cast<std::uint64_t>(source.indices.size() / 3) * leafTrianglesPerSource * 3;
    if (maximumSampleCount <= std::numeric_limits<std::size_t>::max())
        samples.reserve(static_cast<std::size_t>(maximumSampleCount));

    const auto visit=[&](auto&& self,Point3 a,Point3 b,Point3 c,std::uint32_t remaining)->void {
        if(remaining>0) {
            const Point3 ab=Midpoint(a,b),bc=Midpoint(b,c),ca=Midpoint(c,a);
            self(self,a,ab,ca,remaining-1);
            self(self,ab,b,bc,remaining-1);
            self(self,ca,bc,c,remaining-1);
            self(self,ab,bc,ca,remaining-1);
            return;
        }
        samples.push_back(a);
        samples.push_back(b);
        samples.push_back(c);
        result.coveringDiameter=(std::max)(result.coveringDiameter,
            (std::max)({Distance(a,b),Distance(b,c),Distance(c,a)}));
    };
    for(std::size_t i=0;i<source.indices.size();i+=3) {
        visit(visit,Position(source.vertices[source.indices[i]]),
                    Position(source.vertices[source.indices[i+1]]),
                    Position(source.vertices[source.indices[i+2]]),depth);
    }

    const auto lessPoint=[](const Point3& a,const Point3& b) {
        if(a.x!=b.x) return a.x<b.x;
        if(a.y!=b.y) return a.y<b.y;
        return a.z<b.z;
    };
    const auto equalPoint=[](const Point3& a,const Point3& b) {
        return a.x==b.x && a.y==b.y && a.z==b.z;
    };
    std::sort(samples.begin(),samples.end(),lessPoint);
    samples.erase(std::unique(samples.begin(),samples.end(),equalPoint),samples.end());
    for(const auto point:samples)
        result.sampledMaximum=(std::max)(
            result.sampledMaximum,DistanceToMesh(point,targetTriangles,tests));
    return result;
}

} // namespace

GeometricErrorResult EstimateConservativeMeshErrorUpperBound(
    const MeshData& reference,const MeshData& approximation,const GeometricErrorOptions& options) {
    GeometricErrorResult result;
    if(options.maximumTrianglesPerMesh==0 || options.maximumTrianglesPerMesh>256 ||
       options.subdivisionDepth>5 || options.maximumPointTriangleTests==0) {
        result.status=GeometricErrorStatus::invalidOptions;
        return result;
    }
    result.status=ValidateMesh(reference,options);
    if(result.status!=GeometricErrorStatus::none) return result;
    result.status=ValidateMesh(approximation,options);
    if(result.status!=GeometricErrorStatus::none) return result;

    const std::uint64_t subdivisions=std::uint64_t{1}<<(2*options.subdivisionDepth);
    const std::uint64_t refTriangles=reference.indices.size()/3;
    const std::uint64_t approxTriangles=approximation.indices.size()/3;
    const std::uint64_t estimatedTests=
        (refTriangles*subdivisions*3*approxTriangles)+
        (approxTriangles*subdivisions*3*refTriangles);
    if(estimatedTests>options.maximumPointTriangleTests) {
        result.status=GeometricErrorStatus::workLimitExceeded;
        return result;
    }

    const auto forward=EvaluateDirection(reference,approximation,options.subdivisionDepth,
                                         result.pointTriangleTests);
    const auto reverse=EvaluateDirection(approximation,reference,options.subdivisionDepth,
                                         result.pointTriangleTests);
    result.sampledMaximumMeshUnits=(std::max)(forward.sampledMaximum,reverse.sampledMaximum);
    result.maximumCoveringDiameterMeshUnits=(std::max)(forward.coveringDiameter,
                                                        reverse.coveringDiameter);
    result.upperBoundMeshUnits=(std::max)(forward.sampledMaximum+forward.coveringDiameter,
                                           reverse.sampledMaximum+reverse.coveringDiameter);
    if(!std::isfinite(result.upperBoundMeshUnits) ||
       !std::isfinite(result.sampledMaximumMeshUnits) ||
       result.pointTriangleTests>options.maximumPointTriangleTests) {
        result.status=GeometricErrorStatus::numericFailure;
        result.upperBoundMeshUnits=0.0;
        return result;
    }
    result.status=GeometricErrorStatus::none;
    return result;
}

const char* GeometricErrorStatusMessage(GeometricErrorStatus status) noexcept {
    switch(status) {
    case GeometricErrorStatus::none: return "no error";
    case GeometricErrorStatus::invalidOptions: return "invalid geometric-error options";
    case GeometricErrorStatus::emptyMesh: return "empty mesh";
    case GeometricErrorStatus::incompleteTriangleList: return "incomplete triangle list";
    case GeometricErrorStatus::indexOutOfRange: return "index out of range";
    case GeometricErrorStatus::nonFinitePosition: return "non-finite vertex position";
    case GeometricErrorStatus::degenerateTriangle: return "degenerate triangle";
    case GeometricErrorStatus::tooManyTriangles: return "mesh exceeds triangle cap";
    case GeometricErrorStatus::workLimitExceeded: return "geometric-error work limit exceeded";
    case GeometricErrorStatus::numericFailure: return "geometric-error numeric failure";
    }
    return "unknown geometric-error status";
}

} // namespace black::mesh

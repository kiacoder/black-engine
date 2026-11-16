#include "black_mesh_geometric_error.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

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

double DistanceToMesh(Point3 point,const MeshData& mesh,std::uint64_t& tests) {
    double nearest=std::numeric_limits<double>::infinity();
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const Point3 a=Position(mesh.vertices[mesh.indices[i]]);
        const Point3 b=Position(mesh.vertices[mesh.indices[i+1]]);
        const Point3 c=Position(mesh.vertices[mesh.indices[i+2]]);
        nearest=(std::min)(nearest,PointTriangleDistanceSquared(point,a,b,c));
        ++tests;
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
    const auto visit=[&](auto&& self,Point3 a,Point3 b,Point3 c,std::uint32_t remaining)->void {
        if(remaining>0) {
            const Point3 ab=Midpoint(a,b),bc=Midpoint(b,c),ca=Midpoint(c,a);
            self(self,a,ab,ca,remaining-1);
            self(self,ab,b,bc,remaining-1);
            self(self,ca,bc,c,remaining-1);
            self(self,ab,bc,ca,remaining-1);
            return;
        }
        result.sampledMaximum=(std::max)(result.sampledMaximum,DistanceToMesh(a,target,tests));
        result.sampledMaximum=(std::max)(result.sampledMaximum,DistanceToMesh(b,target,tests));
        result.sampledMaximum=(std::max)(result.sampledMaximum,DistanceToMesh(c,target,tests));
        result.coveringDiameter=(std::max)(result.coveringDiameter,
            (std::max)({Distance(a,b),Distance(b,c),Distance(c,a)}));
    };
    for(std::size_t i=0;i<source.indices.size();i+=3) {
        visit(visit,Position(source.vertices[source.indices[i]]),
                    Position(source.vertices[source.indices[i+1]]),
                    Position(source.vertices[source.indices[i+2]]),depth);
    }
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

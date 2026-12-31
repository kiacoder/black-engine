#pragma once
#include "black_intelligence.h"

namespace black::intelligence {
// Transport-facing allowlist for a trusted host. The host creates this
// endpoint for a synchronous owner-thread dispatch and retains Scene/Session
// lifetimes. Do not expose the C++ object or native references across a
// process boundary: serialize only the typed request/result records.
class ProviderEndpointV1 final {
public:
    ProviderEndpointV1(SessionV1& session,const Scene& scene)noexcept:session_(session),scene_(scene){}
    ProviderEndpointV1(const ProviderEndpointV1&)=delete;
    ProviderEndpointV1& operator=(const ProviderEndpointV1&)=delete;
    ErrorV1 Capabilities(CapabilitiesV1& out)const noexcept{return session_.Capabilities(out);}
    ErrorV1 ReadScene(const RequestV1& r,SceneCursorV1 cursor,std::uint32_t limit,ScenePageV1& out)noexcept{
        return session_.ReadScene(r,scene_,cursor,limit,out);
    }
    ErrorV1 ReadDiagnostics(const RequestV1& r,SceneDiagnosticsV1& out)noexcept{
        return session_.ReadDiagnostics(r,scene_,out);
    }
    ErrorV1 ReadLighting(const RequestV1& r,horizon::SceneLightingV1& out)noexcept{
        return session_.ReadLighting(r,scene_,out);
    }
    ErrorV1 ReadMaterial(const RequestV1& r,EntityHandle target,MaterialRecordV1& out)noexcept{
        return session_.ReadMaterial(r,scene_,target,out);
    }
    ErrorV1 ReadRendererDiagnostics(const RequestV1& r,RendererMetricsV1& out)noexcept{
        return session_.ReadRendererDiagnostics(r,scene_,out);
    }
    ErrorV1 ReadEchoDiagnostics(const RequestV1& r,EchoMetricsV1& out)noexcept{
        return session_.ReadEchoDiagnostics(r,scene_,out);
    }
    ErrorV1 ReadEchoControl(const RequestV1& r,EchoControlStateV1& out)noexcept{
        return session_.ReadEchoControl(r,scene_,out);
    }
    ErrorV1 ProposeTransform(const RequestV1& r,const TransformRequestV1& req,ProposalTicketV1& out)noexcept{
        return session_.ProposeTransform(r,scene_,req,out);
    }
    ErrorV1 ProposeCreatePrimitive(const RequestV1& r,const CreatePrimitiveRequestV1& req,ProposalTicketV1& out)noexcept{
        return session_.ProposeCreatePrimitive(r,scene_,req,out);
    }
    ErrorV1 ProposeSun(const RequestV1& r,const SunRequestV1& req,ProposalTicketV1& out)noexcept{
        return session_.ProposeSun(r,scene_,req,out);
    }
    ErrorV1 ProposeMaterial(const RequestV1& r,const MaterialRequestV1& req,ProposalTicketV1& out)noexcept{
        return session_.ProposeMaterial(r,scene_,req,out);
    }
    ErrorV1 ProposeEchoControl(const RequestV1& r,const EchoControlRequestV1& req,ProposalTicketV1& out)noexcept{
        return session_.ProposeEchoControl(r,scene_,req,out);
    }
private:
    SessionV1& session_;
    const Scene& scene_;
};
} // namespace black::intelligence

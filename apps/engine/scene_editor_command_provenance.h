#pragma once

#include "scene.h"
#include <cstdint>
#include <memory>
#include <new>

namespace black::app {

// Process-local observations for deferred/modal editor commands. The Scene
// already provides a lifetime identity and generation-checked entity handles;
// do not create a second Scene identity or serialize this observation.
struct EditorCommandRevisionsV1 {
    std::uint64_t metadata=0,project=0,interaction=0,document=0;
    bool operator==(const EditorCommandRevisionsV1&) const noexcept=default;
};
enum class EditorCommandValidityV1 {
    Current, Missing, Expired, Foreign, Stale, InvalidTarget
};

class EditorCommandOwnerV1;
class EditorCommandObservationV1 {
    struct Token {};
    std::weak_ptr<const Token> owner_;
    std::uint64_t sceneIdentity_=0,sceneRevision_=0;
    EditorCommandRevisionsV1 revisions_{};
    EntityHandle target_{};
    friend class EditorCommandOwnerV1;
public:
    // The weak control block never extends the controller/window lifetime.
    [[nodiscard]] bool OwnerExpired() const noexcept {return owner_.expired();}
};

class EditorCommandOwnerV1 final {
    using Token=EditorCommandObservationV1::Token;
    std::shared_ptr<const Token> token_;
    [[nodiscard]] EditorCommandValidityV1 InspectOwner(const EditorCommandObservationV1& observed) const noexcept {
        const std::weak_ptr<const Token> empty;
        if(!observed.owner_.owner_before(empty)&&!empty.owner_before(observed.owner_))
            return EditorCommandValidityV1::Missing;
        auto retained=observed.owner_.lock();
        if(!retained)return EditorCommandValidityV1::Expired;
        if(!token_||retained!=token_)return EditorCommandValidityV1::Foreign;
        return EditorCommandValidityV1::Current;
    }
public:
    EditorCommandOwnerV1() noexcept {
        try{token_=std::make_shared<const Token>();}catch(const std::bad_alloc&){}
    }
    EditorCommandOwnerV1(const EditorCommandOwnerV1&)=delete;
    EditorCommandOwnerV1& operator=(const EditorCommandOwnerV1&)=delete;
    EditorCommandOwnerV1(EditorCommandOwnerV1&&)=delete;
    EditorCommandOwnerV1& operator=(EditorCommandOwnerV1&&)=delete;

    [[nodiscard]] EditorCommandObservationV1 Observe(const Scene& scene,
        EditorCommandRevisionsV1 revisions,EntityHandle target={}) const noexcept {
        EditorCommandObservationV1 observed;
        if(!token_)return observed; // allocation failure: fail closed
        observed.owner_=token_;observed.sceneIdentity_=scene.IdentityV1();
        observed.sceneRevision_=scene.Revision();observed.revisions_=revisions;
        observed.target_=target;return observed;
    }
    [[nodiscard]] EditorCommandValidityV1 Inspect(const EditorCommandObservationV1& observed,
        const Scene& scene,EditorCommandRevisionsV1 revisions,EntityHandle target={}) const noexcept {
        const auto owner=InspectOwner(observed);
        if(owner!=EditorCommandValidityV1::Current)return owner;
        if(observed.sceneIdentity_!=scene.IdentityV1()||observed.sceneRevision_!=scene.Revision()||
           observed.revisions_!=revisions)return EditorCommandValidityV1::Stale;
        if(observed.target_!=target||(target&&!scene.IsAlive(target)))return EditorCommandValidityV1::InvalidTarget;
        return EditorCommandValidityV1::Current;
    }
    // Only to refresh a repeated command after its OWN successful mutation.
    // Never use this weaker predicate as authorization for a mutation.
    [[nodiscard]] bool SameOwnerAndScene(const EditorCommandObservationV1& observed,
        const Scene& scene) const noexcept {
        return InspectOwner(observed)==EditorCommandValidityV1::Current&&
               observed.sceneIdentity_==scene.IdentityV1();
    }
};

} // namespace black::app

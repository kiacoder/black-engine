
#pragma once
#include "rotating_ccd2d.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace black::two_d::rigid {
using Id=std::uint64_t;
struct Material { double friction=.6,restitution=0; };
enum class ContactGatherAxis { x, adaptive };
struct Config {
    Vector gravity{0,9.81};
    unsigned substeps=4,velocity_iterations=8,position_iterations=4;
    // Default accepts the full supported bounded world. Explicit smaller limits remain valid.
    std::size_t capacity=96;
    bool static_ccd=false;
    unsigned sweep_budget=48;
    bool moving_ccd=false; // experimental shared-clock CCD for dynamic pairs
    unsigned continuation_budget=0; // 0 preserves first-hit clipping; max 8 events/substep
    bool initial_contact_pass=false; // resolve touching pairs before event-mode drift
    bool sorted_contact_gather=true; // conservative indexed broad phase; false selects reference
    ContactGatherAxis contact_gather_axis=ContactGatherAxis::adaptive; // small worlds keep brute force
    bool index_moving_ccd=false; // opt-in swept broad phase
    bool tight_moving_ccd=false; // opt-in local rotating support certificate
    bool advance_to_deferred_impact=false; // use safe drift when event work is exhausted
    bool recover_timed_corners=false; // closest feature for an otherwise empty timed hit
    bool profile_moving_ccd=false; // work counts, no clocks in the solver
    bool recover_initial_corners=false; // narrow pre-drift fallback for approaching corners
    bool retry_released_sweeps=false; // certify release from the time-zero skin
};
enum class CreateError {
    none, capacity_exhausted, id_exhausted, invalid_box, static_body_motion,
    invalid_friction, invalid_restitution
};
struct CreateResult {
    std::optional<Id> id;
    CreateError error=CreateError::none;
    explicit operator bool() const noexcept { return id.has_value(); }
};
[[nodiscard]] inline constexpr const char* create_error_message(CreateError error) noexcept {
    switch(error) {
        case CreateError::none: return "body created";
        case CreateError::capacity_exhausted: return "rigid world capacity exhausted";
        case CreateError::id_exhausted: return "rigid body ID space exhausted";
        case CreateError::invalid_box: return "invalid rigid box";
        case CreateError::static_body_motion: return "static body must have zero velocity and spin";
        case CreateError::invalid_friction: return "friction must be in [0,1]";
        case CreateError::invalid_restitution: return "restitution must be in [0,1]";
    }
    return "unknown rigid body creation error";
}
struct Contact {
    Id a{},b{};
    Vector point{},normal{};
    unsigned feature{};
    double impulse{},tangent_impulse{},separation{};
};
enum class CcdCap { sweep, event };
struct CcdCapTrace {
    CcdCap kind{};
    Id a{},b{};
    double from{},boundary{},committed{}; // full-tick fractions
    unsigned evaluations{}; // work in the selected sweep only
};
struct MovingCcdWork {
    std::size_t plans{},pair_visits{},sweep_queries{},indexed_plans{},dense_fallbacks{};
};
struct CcdContactWork {
    std::size_t timed_solves{}, gathered_pairs{}, multi_pair_solves{};
    std::size_t selected_missing{}, repeated_selections{}, zero_advance_solves{}, recovered_corners{};
    Id first_missing_a{},first_missing_b{}; // selected pair not found by the manifold gather
    std::optional<double> min_advance_fraction; // full-tick units, excludes cutoff and prepass
};
struct Step {
    bool advanced{};
    std::size_t warm_points{},pair_checks{},ccd_hits{},ccd_limited{}; // pair_checks excludes broad-phase rejects
    std::optional<double> first_impact; // fraction of this 60 Hz tick
    std::size_t ccd_event_limited{};
    double ccd_unspent_fraction{}; // unsimulated fraction of the full tick, event mode
    std::size_t ccd_initial_pairs{}; // pre-drift manifolds, not new time-of-impact events
    MovingCcdWork moving_ccd_work{};
    CcdContactWork ccd_contact_work{}; // populated only by the event-mode profiler
    std::array<CcdCapTrace,4> ccd_caps{}; // event-mode cap for each substep, when profiling
    std::size_t ccd_initial_corners{}; // subset of initial pairs; never timed hits
};

class World {
    struct Entry { Id id; Box box; Material material; };
    struct Prediction { Box end; SpinMotion motion; double radius; };
    struct Stop { SweepStatus status; double fraction; Id a{},b{}; unsigned evaluations{}; };
    struct SweepBounds { Vector lo,hi; std::size_t index; };
    struct ContactSpan { double lo,hi; std::size_t index; };
    struct Pair { std::size_t a,b; Manifold m; };
    struct Constraint {
        std::size_t a,b;
        Vector point,normal;
        unsigned feature;
        double separation, inv_n,inv_t,bounce,mu,total_n=0,total_t=0;
    };
    Config cfg_;
    Id next_id_=1;
    std::vector<Entry> bodies_,scratch_;
    std::vector<Pair> pairs_;
    std::vector<ContactSpan> contact_spans_;
    std::vector<Prediction> predictions_;
    std::vector<SweepBounds> sweep_bounds_;
    std::vector<std::size_t> sweep_pairs_;
    std::vector<Constraint> constraints_;
    std::vector<Contact> visible_,last_,pending_;
    static constexpr double dt=1.0/60.0,skin=.002,slop=.0015;
    auto find(Id id) noexcept {
        return std::lower_bound(bodies_.begin(),bodies_.end(),id,
                               [](const Entry& e,Id key){ return e.id<key; });
    }
    auto find(Id id) const noexcept {
        return std::lower_bound(bodies_.begin(),bodies_.end(),id,
                               [](const Entry& e,Id key){ return e.id<key; });
    }
    static double im(const Box& a) noexcept {return a.mass==0?0:1/a.mass;}
    static double ii(const Box& a) noexcept {return a.mass==0?0:1/angular::inertia(a);}
    static Vector tangent(Vector n) noexcept {return {-n.y,n.x};}
    static double inverse_row(const Box& a,const Box& b,Vector point,Vector n) noexcept {
        const auto l=cross(point-a.center,n),r=cross(point-b.center,n);
        return im(a)+im(b)+ii(a)*l*l+ii(b)*r*r;
    }
    static void push(Box& a,Box& b,Vector p,Vector impulse) noexcept {
        angular::detail::change(a,p,impulse*(-1));
        angular::detail::change(b,p,impulse);
    }
    static double relative_speed(const Box& a,const Box& b,Vector p,Vector axis) noexcept {
        return dot(angular::velocity_at(b,p)-angular::velocity_at(a,p),axis);
    }
    static bool coarse(const Box& a,const Box& b) noexcept {
        const auto delta=a.center-b.center;
        const double r=a.half.x+a.half.y+b.half.x+b.half.y+skin;
        return std::abs(delta.x)<=r&&std::abs(delta.y)<=r;
    }
    // Opt-in fast-body sweep versus static rectangles. First-hit clipping
    // discards the remainder of this substep; ordinary manifold impulses
    // handle the response. Existing contacts remain on the discrete solver.
    bool integrate(double h,unsigned substep,Step& info) noexcept {
        for(auto& e:scratch_) {
            auto end=e.box;
            if(!angular::advance(end,h,cfg_.gravity)) return false;
            if(cfg_.static_ccd&&end.mass!=0) {
                const SpinMotion motion{end.center-e.box.center,e.box.spin*h};
                const double radius=std::hypot(end.half.x,end.half.y);
                const double travel=std::hypot(motion.translation.x,motion.translation.y)+
                                    radius*std::abs(motion.radians);
                if(travel>=.5*std::min(end.half.x,end.half.y)) {
                    double fraction=1; SweepStatus outcome=SweepStatus::miss;
                    const auto mid=e.box.center+motion.translation*.5;
                    const auto sweep_half=Vector{.5*std::abs(motion.translation.x)+radius+skin,
                                                 .5*std::abs(motion.translation.y)+radius+skin};
                    for(const auto& wall:scratch_) {
                        if(wall.box.mass!=0) continue;
                        const detail::Frame static_frame(wall.box);
                        const auto d=static_frame.center-mid;
                        if(std::abs(d.x)>sweep_half.x+static_frame.radius({1,0})||
                           std::abs(d.y)>sweep_half.y+static_frame.radius({0,1})) continue;
                        const auto hit=sweep_rotating_boxes(e.box,motion,wall.box,{},cfg_.sweep_budget);
                        if(hit.status==SweepStatus::invalid) return false;
                        if((hit.status==SweepStatus::impact||hit.status==SweepStatus::limited)&&
                           (hit.fraction<fraction||(hit.fraction==fraction&&outcome==SweepStatus::miss))) {
                            fraction=hit.fraction; outcome=hit.status;
                        }
                    }
                    if(outcome==SweepStatus::impact||outcome==SweepStatus::limited) {
                        auto clipped=pose_at(e.box,motion,fraction);
                        clipped.velocity=end.velocity; end=clipped;
                        if(outcome==SweepStatus::limited) ++info.ccd_limited;
                        else {
                            ++info.ccd_hits;
                            const double when=(double(substep)+fraction)/cfg_.substeps;
                            if(!info.first_impact||when<*info.first_impact) info.first_impact=when;
                        }
                    }
                }
            }
            e.box=end;
        }
        return true;
    }

    // Each center follows the segment between its old and predicted pose.
    // Circumscribed radius covers every intermediate orientation. Full skin
    // per body also leaves slack for rounding at valid coordinate limits.
    bool index_predictions(std::size_t dense_limit) noexcept {
        sweep_bounds_.clear(); sweep_pairs_.clear();
        auto lo=scratch_.front().box.center,hi=lo;
        for(std::size_t i=0;i<scratch_.size();++i) {
            const auto pose=scratch_[i].box.center,end=predictions_[i].end.center;
            const Vector minimum{std::min(pose.x,end.x),std::min(pose.y,end.y)};
            const Vector maximum{std::max(pose.x,end.x),std::max(pose.y,end.y)};
            const auto r=predictions_[i].radius+skin;
            lo={std::min(lo.x,minimum.x),std::min(lo.y,minimum.y)};
            hi={std::max(hi.x,maximum.x),std::max(hi.y,maximum.y)};
            sweep_bounds_.push_back({minimum-Vector{r,r},maximum+Vector{r,r},i});
        }
        if(hi.y-lo.y>hi.x-lo.x)
            for(auto& bounds:sweep_bounds_) {
                std::swap(bounds.lo.x,bounds.lo.y);
                std::swap(bounds.hi.x,bounds.hi.y);
            }
        std::sort(sweep_bounds_.begin(),sweep_bounds_.end(),[](const auto& a,const auto& b) {
            return std::pair{a.lo.x,a.index}<std::pair{b.lo.x,b.index};
        });
        const auto count=scratch_.size();
        for(auto a=sweep_bounds_.begin();a!=sweep_bounds_.end();++a)
            for(auto b=a+1;b!=sweep_bounds_.end()&&b->lo.x<=a->hi.x;++b) {
                if(a->lo.y>b->hi.y||b->lo.y>a->hi.y) continue;
                if(sweep_pairs_.size()==dense_limit) return false;
                const auto i=std::min(a->index,b->index),j=std::max(a->index,b->index);
                sweep_pairs_.push_back(i*count+j);
            }
        // Keep the all-pairs order, including its limit/impact tie behavior.
        std::sort(sweep_pairs_.begin(),sweep_pairs_.end());
        return true;
    }

    // Predict every pose from one shared snapshot; do not mutate it until the
    // globally earliest safe boundary has been selected.
    template<bool profile>
    Stop plan_moving_impl(double h,Vector gravity,MovingCcdWork& work) noexcept {
        if constexpr(profile) ++work.plans;
        predictions_.clear();
        for(const auto& e:scratch_) {
            auto end=e.box;
            if(!angular::advance(end,h,gravity)) return {SweepStatus::invalid,0};
            predictions_.push_back({end,{end.center-e.box.center,e.box.spin*h},
                                    std::hypot(end.half.x,end.half.y)});
        }
        double fraction=1;
        auto outcome=SweepStatus::miss;
        Id selected_a=0,selected_b=0;
        unsigned evaluations=0;
        const auto scan=[&](std::size_t i,std::size_t j) {
            const auto& a=scratch_[i].box; const auto& b=scratch_[j].box;
            if((a.mass==0||b.mass==0)&&(!cfg_.static_ccd||(a.mass==0&&b.mass==0)))
                return true;
            const auto& pa=predictions_[i]; const auto& pb=predictions_[j];
            const auto relative=pb.motion.translation-pa.motion.translation;
            if(relative.x==0&&relative.y==0&&pa.motion.radians==0&&pb.motion.radians==0)
                return true;
            const auto separation_start=b.center-a.center, separation_end=separation_start+relative*fraction;
            const double radius=pa.radius+pb.radius+skin;
            if(std::min(separation_start.x,separation_end.x)>radius||std::max(separation_start.x,separation_end.x)<-radius||
               std::min(separation_start.y,separation_end.y)>radius||std::max(separation_start.y,separation_end.y)<-radius)
                return true;
            if constexpr(profile) ++work.sweep_queries;
            const auto hit=sweep_rotating_boxes(a,pa.motion,b,pb.motion,cfg_.sweep_budget,
                                                 cfg_.tight_moving_ccd?SweepBound::local_projection:
                                                                       SweepBound::global_radius,
                                                 cfg_.retry_released_sweeps);
            if(hit.status==SweepStatus::invalid) return false;
            if((hit.status==SweepStatus::impact||hit.status==SweepStatus::limited)&&
               (hit.fraction<fraction||(hit.fraction==fraction&&
                 (outcome==SweepStatus::miss||hit.status==SweepStatus::limited)))) {
                fraction=hit.fraction; outcome=hit.status;
                // The selected pair also drives timed-corner recovery;
                // it is not solely diagnostic metadata.
                if constexpr(profile) evaluations=hit.evaluations;
                if(profile||cfg_.recover_timed_corners) {
                    selected_a=scratch_[i].id; selected_b=scratch_[j].id;
                }
            }
            return true;
        };
        const auto count=scratch_.size();
        const auto full=count>1?count*(count-1)/2:0;
        const bool attempt=cfg_.index_moving_ccd&&count>8;
        if(attempt&&index_predictions(full/2)) {
            if constexpr(profile) {
                ++work.indexed_plans;
                work.pair_visits+=sweep_pairs_.size();
            }
            for(const auto key:sweep_pairs_)
                if(!scan(key/count,key%count)) return {SweepStatus::invalid,0};
        } else {
            if constexpr(profile) {
                if(attempt) ++work.dense_fallbacks;
                work.pair_visits+=full;
            }
            for(std::size_t i=0;i<count;++i)
                for(std::size_t j=i+1;j<count;++j)
                    if(!scan(i,j)) return {SweepStatus::invalid,0};
        }
        return {outcome,fraction,selected_a,selected_b,evaluations};
    }
    Stop plan_moving(double h,Vector gravity,Step& info) noexcept {
        return cfg_.profile_moving_ccd?plan_moving_impl<true>(h,gravity,info.moving_ccd_work):
                                       plan_moving_impl<false>(h,gravity,info.moving_ccd_work);
    }
    void apply_prediction(double fraction) noexcept {
        for(std::size_t i=0;i<scratch_.size();++i) {
            auto& box=scratch_[i].box;
            if(box.mass==0) continue;
            const auto& next=predictions_[i];
            box=fraction==1?next.end:pose_at(box,next.motion,fraction);
            box.velocity=next.end.velocity;
        }
    }

    bool integrate_moving(double h,unsigned substep,Step& info) noexcept {
        const auto stop=plan_moving(h,cfg_.gravity,info);
        if(stop.status==SweepStatus::invalid) return false;
        apply_prediction(stop.fraction);
        if(stop.status==SweepStatus::limited) ++info.ccd_limited;
        if(stop.status==SweepStatus::impact) record_impact(info,substep,stop.fraction);
        return true;
    }
    void record_impact(Step& info,unsigned substep,double fraction) const noexcept {
        ++info.ccd_hits;
        const double when=(double(substep)+fraction)/cfg_.substeps;
        if(!info.first_impact||when<*info.first_impact) info.first_impact=when;
    }
    bool resolve_contacts(Step& info,bool warm=true) {
        gather(info.pair_checks);
        return solve_gathered_contacts(info,warm);
    }
    bool solve_gathered_contacts(Step& info,bool warm) {
        prepare(info.warm_points,warm); solve_velocity(); solve_position();
        for(const auto& e:scratch_)
            if(!angular::valid(e.box)) return false;
        cache();
        return true;
    }
    void trace_cap(Step& info,unsigned substep,CcdCap kind,const Stop& stop,
                   double elapsed,double boundary,double committed) const noexcept {
        if(!cfg_.profile_moving_ccd) return;
        const auto tick_time=[&](double f) {return (double(substep)+f)/cfg_.substeps;};
        info.ccd_caps[substep]={kind,stop.a,stop.b,tick_time(elapsed),tick_time(boundary),
                               tick_time(committed),stop.evaluations};
    }
    bool recover_corner(const Stop& stop) {
        const auto index=[&](Id id) {
            return std::size_t(std::lower_bound(scratch_.begin(),scratch_.end(),id,
                [](const Entry& entry,Id key){return entry.id<key;})-scratch_.begin());
        };
        auto i=index(stop.a),j=index(stop.b);
        if(j<i) std::swap(i,j);
        const auto key=std::pair{i,j};
        const auto at=std::lower_bound(pairs_.begin(),pairs_.end(),key,
            [](const Pair& p,const auto& k){return std::pair{p.a,p.b}<k;});
        if(at!=pairs_.end()&&at->a==i&&at->b==j) return false;
        const auto manifold=detail::timed_corner_contact(scratch_[i].box,scratch_[j].box);
        if(!manifold.count) return false;
        pairs_.insert(at,{i,j,manifold});
        return true;
    }
    bool advance_events(double h,unsigned substep,Step& info) {
        // Semi-implicit kick once per configured substep. Splitting drift
        // after contacts must not multiply gravity by the number of events.
        for(auto& e:scratch_) {
            if(e.box.mass==0) continue;
            e.box.velocity=e.box.velocity+cfg_.gravity*h;
            if(!angular::valid(e.box)) return false;
        }
        double elapsed=0;
        unsigned resolved=0;
        std::array<std::pair<Id,Id>,8> prior{}; // timed selections this substep
        bool first_solve=true;
        // Already-touching pairs are deliberately not new sweep hits. Solve
        // their narrow manifolds before we let either body drift through.
        // Do not turn the wider discrete contact skin into an early bounce.
        if(cfg_.initial_contact_pass) {
            gather(info.pair_checks,&info);
            if(!pairs_.empty()) {
                info.ccd_initial_pairs+=pairs_.size();
                if(!solve_gathered_contacts(info,false)) return false;
                first_solve=false;
            }
        }
        while(elapsed<1) {
            const double remaining=1-elapsed;
            const auto stop=plan_moving(h*remaining,{},info);
            if(stop.status==SweepStatus::invalid) return false;
            const double next=elapsed+stop.fraction*remaining;
            if(stop.status==SweepStatus::impact&&resolved==cfg_.continuation_budget) {
                ++info.ccd_event_limited;
                double committed=elapsed;
                if(cfg_.advance_to_deferred_impact&&next>elapsed) {
                    // Same boundary used by a regular solve. Do not impulse
                    // the deferred pair or publish contacts from the old pose.
                    apply_prediction(stop.fraction);
                    last_.clear();
                    committed=next;
                }
                trace_cap(info,substep,CcdCap::event,stop,elapsed,next,committed);
                info.ccd_unspent_fraction+=(1-committed)/cfg_.substeps;
                return true;
            }
            apply_prediction(stop.fraction);
            if(stop.status==SweepStatus::impact) {
                record_impact(info,substep,next);
                ++resolved;
            }
            if(stop.status==SweepStatus::limited) {
                ++info.ccd_limited;
                trace_cap(info,substep,CcdCap::sweep,stop,elapsed,next,next);
                info.ccd_unspent_fraction+=(1-next)/cfg_.substeps;
                // The manifold skin is wider than the sweep margin.
                // Do not generate an early bounce at an uncertified contact.
                last_.clear();
                return true;
            }
            gather(info.pair_checks);
            if(stop.status==SweepStatus::impact&&cfg_.recover_timed_corners&&recover_corner(stop)&&
               cfg_.profile_moving_ccd) ++info.ccd_contact_work.recovered_corners;
            if(cfg_.profile_moving_ccd&&stop.status==SweepStatus::impact) {
                auto& work=info.ccd_contact_work;
                ++work.timed_solves;
                work.gathered_pairs+=pairs_.size();
                if(pairs_.size()>1) ++work.multi_pair_solves;
                const auto key=std::minmax(stop.a,stop.b);
                const std::pair<Id,Id> selected{key.first,key.second};
                const auto matches=[&](const Pair& p) {
                    const auto ids=std::minmax(scratch_[p.a].id,scratch_[p.b].id);
                    return ids.first==selected.first&&ids.second==selected.second;
                };
                if(std::none_of(pairs_.begin(),pairs_.end(),matches)) {
                    if(work.selected_missing==0) {
                        work.first_missing_a=selected.first;
                        work.first_missing_b=selected.second;
                    }
                    ++work.selected_missing;
                }
                auto end=prior.begin()+(resolved-1);
                if(std::find(prior.begin(),end,selected)!=end) ++work.repeated_selections;
                *end=selected;
                const auto delta=(next-elapsed)/cfg_.substeps;
                if(delta==0) ++work.zero_advance_solves;
                if(!work.min_advance_fraction||delta<*work.min_advance_fraction)
                    work.min_advance_fraction=delta;
            }
            if(!solve_gathered_contacts(info,first_solve)) return false;
            first_solve=false;
            if(stop.status==SweepStatus::miss||next>=1) return true;
            // Keep the most recent cache for publication if the next
            // prediction stops on its event budget, but do not warm-start
            // a second solve inside this substep with impulses just applied.
            elapsed=next;
        }
        return true;
    }
    void gather(std::size_t& checks,Step* initial=nullptr) {
        pairs_.clear();
        const auto visit=[&](std::size_t i,std::size_t j) {
            const auto& a=scratch_[i].box; const auto& b=scratch_[j].box;
            if((a.mass==0&&b.mass==0)||(initial&&!cfg_.static_ccd&&(a.mass==0||b.mass==0)))
                return;
            ++checks;
            if(!coarse(a,b)) return;
            auto m=box_manifold(a,b,initial?rotating_sweep_skin:skin);
            if(!m.count&&initial&&cfg_.recover_initial_corners) {
                m=detail::initial_corner_contact(a,b);
                if(m.count) {
                    if(relative_speed(a,b,m.points[0].position,m.normal)<0)
                        ++initial->ccd_initial_corners;
                    else m.count=0;
                }
            }
            if(m.count) pairs_.push_back({i,j,m});
        };
        const bool adaptive=cfg_.contact_gather_axis==ContactGatherAxis::adaptive;
        if(!cfg_.sorted_contact_gather||(adaptive&&scratch_.size()<=8)) {
            for(std::size_t i=0;i<scratch_.size();++i)
                for(std::size_t j=i+1;j<scratch_.size();++j) visit(i,j);
            return;
        }
        // Each interval contains every orientation. Use the same L1 radius
        // as coarse(), with a full skin per body, so rounding at valid world
        // coordinate limits cannot reject a pair that coarse() would accept.
        bool use_y=false;
        if(adaptive) {
            auto lo=scratch_.front().box.center,hi=lo;
            for(const auto& e:scratch_) {
                const auto c=e.box.center;
                lo.x=std::min(lo.x,c.x); hi.x=std::max(hi.x,c.x);
                lo.y=std::min(lo.y,c.y); hi.y=std::max(hi.y,c.y);
            }
            // A cheap heuristic, not a guarantee of the fewest overlaps.
            // Radius bounds are identical on both axes; prefer x on ties.
            use_y=(hi.y-lo.y)>(hi.x-lo.x);
        }
        contact_spans_.clear();
        for(std::size_t i=0;i<scratch_.size();++i) {
            const auto& b=scratch_[i].box;
            const double r=b.half.x+b.half.y+skin;
            const auto center=use_y?b.center.y:b.center.x;
            contact_spans_.push_back({center-r,center+r,i});
        }
        std::sort(contact_spans_.begin(),contact_spans_.end(),[](const auto& a,const auto& b) {
            return std::pair{a.lo,a.index}<std::pair{b.lo,b.index};
        });
        for(auto a=contact_spans_.begin();a!=contact_spans_.end();++a)
            for(auto b=a+1;b!=contact_spans_.end()&&b->lo<=a->hi;++b)
                visit(std::min(a->index,b->index),std::max(a->index,b->index));
        // Constraint order and warm-start cache order must match the baseline.
        std::sort(pairs_.begin(),pairs_.end(),[](const auto& a,const auto& b) {
            return std::pair{a.a,a.b}<std::pair{b.a,b.b};
        });
    }
    void prepare(std::size_t& reused,bool warm) {
        constraints_.clear();
        const auto key=[](const Contact& c){ return std::pair{c.a,c.b}; };
        for(const auto& pair:pairs_) {
            const auto& a=scratch_[pair.a]; const auto& b=scratch_[pair.b];
            const auto begin=std::lower_bound(last_.begin(),last_.end(),std::pair{a.id,b.id},
                [&](const Contact& c,const auto& k){ return key(c)<k; });
            for(std::size_t n=0;n<pair.m.count;++n) {
                const auto& c=pair.m.points[n];
                const auto normal=pair.m.normal;
                const auto closing=relative_speed(a.box,b.box,c.position,normal);
                const auto bounce=closing<-1.0?-closing*std::max(a.material.restitution,b.material.restitution):0;
                Constraint row{pair.a,pair.b,c.position,normal,c.feature,c.separation,
                    1/inverse_row(a.box,b.box,c.position,normal),
                    1/inverse_row(a.box,b.box,c.position,tangent(normal)),bounce,
                    std::sqrt(a.material.friction*b.material.friction)};
                for(auto it=begin;warm&&it!=last_.end()&&it->a==a.id&&it->b==b.id;++it) {
                    const auto delta=it->point-c.position;
                    if(it->feature==c.feature&&dot(delta,delta)<.02&&dot(it->normal,normal)>.98) {
                        row.total_n=it->impulse; row.total_t=it->tangent_impulse;
                        ++reused; break;
                    }
                }
                constraints_.push_back(row);
            }
        }
    }
    void solve_velocity() noexcept {
        for(const auto& c:constraints_)
            push(scratch_[c.a].box,scratch_[c.b].box,c.point,
                 c.normal*c.total_n+tangent(c.normal)*c.total_t);
        for(unsigned iteration=0;iteration<cfg_.velocity_iterations;++iteration)
            for(auto& c:constraints_) {
                auto& a=scratch_[c.a].box; auto& b=scratch_[c.b].box;
                const auto before=c.total_n;
                c.total_n=std::max(0.0,before+(c.bounce-relative_speed(a,b,c.point,c.normal))*c.inv_n);
                push(a,b,c.point,c.normal*(c.total_n-before));
                const auto t=tangent(c.normal);
                const auto old=c.total_t, limit=c.mu*c.total_n;
                c.total_t=std::clamp(old-relative_speed(a,b,c.point,t)*c.inv_t,-limit,limit);
                push(a,b,c.point,t*(c.total_t-old));
            }
    }
    void solve_position() noexcept {
        constexpr double two_pi=2*std::numbers::pi_v<double>;
        for(unsigned it=0;it<cfg_.position_iterations;++it)
            for(const auto& pair:pairs_) {
                auto& a=scratch_[pair.a].box; auto& b=scratch_[pair.b].box;
                const auto m=box_manifold(a,b);
                for(std::size_t k=0;k<m.count;++k) {
                    const auto& c=m.points[k];
                    const double error=std::clamp(-c.separation-slop,0.0,.2);
                    if(error==0) continue;
                    const auto push_=m.normal*(.3*error/inverse_row(a,b,c.position,m.normal));
                    a.angle=std::remainder(a.angle-ii(a)*cross(c.position-a.center,push_),two_pi);
                    b.angle=std::remainder(b.angle+ii(b)*cross(c.position-b.center,push_),two_pi);
                    a.center=a.center-push_*im(a); b.center=b.center+push_*im(b);
                }
            }
    }
    void cache() {
        pending_.clear();
        for(const auto& c:constraints_) pending_.push_back({scratch_[c.a].id,scratch_[c.b].id,
            c.point,c.normal,c.feature,c.total_n,c.total_t,c.separation});
        last_.swap(pending_);
    }
public:
    explicit World(Config c={}) : cfg_(c) {
        if(!angular::bounded(c.gravity,1e3)||(c.substeps!=1&&c.substeps!=2&&c.substeps!=4)||
           c.velocity_iterations==0||c.velocity_iterations>24||
           c.position_iterations>12||c.capacity==0||c.capacity>96||c.sweep_budget==0||c.sweep_budget>128||
           c.continuation_budget>8||(c.continuation_budget&&!c.moving_ccd)||
           (c.initial_contact_pass&&!c.continuation_budget)||
           (c.advance_to_deferred_impact&&!c.initial_contact_pass)||
           (c.recover_timed_corners&&!c.continuation_budget)||
           (c.recover_initial_corners&&!c.initial_contact_pass)||
           (c.retry_released_sweeps&&!c.initial_contact_pass))
            throw std::invalid_argument("invalid rotating world config");
        const auto pair_count=c.capacity*(c.capacity-1)/2;
        bodies_.reserve(c.capacity); scratch_.reserve(c.capacity); pairs_.reserve(pair_count);
        predictions_.reserve(c.capacity);
        if(c.index_moving_ccd) {
            sweep_bounds_.reserve(c.capacity);
            sweep_pairs_.reserve(pair_count/2);
        }
        if(c.sorted_contact_gather) contact_spans_.reserve(c.capacity);
        constraints_.reserve(pair_count*2); visible_.reserve(pair_count*2);
        last_.reserve(pair_count*2); pending_.reserve(pair_count*2);
    }
    World(const World&)=delete;
    World& operator=(const World&)=delete;
    [[nodiscard]] std::size_t capacity() const noexcept { return cfg_.capacity; }
    [[nodiscard]] std::size_t size() const noexcept { return bodies_.size(); }
    // Detailed, transactional creation. Errors use the original validation
    // precedence; a moving static body has a specific actionable diagnosis.
    [[nodiscard]] CreateResult create_checked(Box box,Material material={}) {
        if(bodies_.size()==cfg_.capacity) return {{},CreateError::capacity_exhausted};
        if(next_id_==std::numeric_limits<Id>::max()) return {{},CreateError::id_exhausted};
        if(box.mass==0&&(box.velocity.x!=0||box.velocity.y!=0||box.spin!=0))
            return {{},CreateError::static_body_motion};
        if(!angular::valid(box)) return {{},CreateError::invalid_box};
        if(!(material.friction>=0&&material.friction<=1)) return {{},CreateError::invalid_friction};
        if(!(material.restitution>=0&&material.restitution<=1)) return {{},CreateError::invalid_restitution};
        const auto id=next_id_;
        bodies_.push_back({id,box,material});
        ++next_id_;
        visible_.clear();
        return {id,CreateError::none};
    }
    // Compatibility API: existing optional-return callers remain source-compatible.
    [[nodiscard]] std::optional<Id> create(Box box,Material material={}) {
        return create_checked(box,material).id;
    }
    [[nodiscard]] std::optional<Box> read(Id id) const noexcept {
        const auto it=find(id);
        if(it==bodies_.end()||it->id!=id) return {};
        return it->box;
    }
    [[nodiscard]] bool destroy(Id id) noexcept {
        const auto it=find(id);
        if(it==bodies_.end()||it->id!=id) return false;
        bodies_.erase(it); visible_.clear(); return true;
    }
    [[nodiscard]] bool impulse(Id id,Vector point,Vector impulse_) noexcept {
        const auto it=find(id);
        if(it==bodies_.end()||it->id!=id||!angular::impulse_at(it->box,point,impulse_))
            return false;
        visible_.clear(); return true;
    }
    std::span<const Contact> contacts() const noexcept { return visible_; }
    [[nodiscard]] Step tick() {
        scratch_.assign(bodies_.begin(),bodies_.end());
        last_.assign(visible_.begin(),visible_.end());
        Step info;
        for(unsigned step=0;step<cfg_.substeps;++step) {
            const double h=dt/cfg_.substeps;
            if(cfg_.continuation_budget) {
                if(!advance_events(h,step,info)) return {};
            } else if(!(cfg_.moving_ccd?integrate_moving(h,step,info):integrate(h,step,info))||
                      !resolve_contacts(info)) return {};
        }
        bodies_.swap(scratch_); visible_.swap(last_);
        info.advanced=true; return info;
    }
};
} // namespace black::two_d::rigid

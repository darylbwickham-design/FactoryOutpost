#pragma once
// Pure selection rules shared by the world registry and the offline fixture.
// Input order is canonical profile ID order. No plugin load-order priority.
namespace OutpostRules
{
enum class Fault { None, Duplicate, Competing, Missing, Base, Permission };
struct Decision { Fault Reason; int Base; int Source; };

template<class Profiles,class Id>
constexpr Decision Select(const Profiles& ProfilesById,int Count,const Id& Vanilla,const Id& Required,const Id& Empty)
{
    int Base=-1;
    for (int I=0; I<Count; ++I)
    {
        const auto& P=*ProfilesById[I];
        if (I && ProfilesById[I-1]->ProfileId==P.ProfileId) return {Fault::Duplicate,Base,I};
        if (P.BaseProfileId!=Empty) continue;
        if (Base>=0) return {Fault::Competing,Base,I};
        Base=I;
    }
    if (Required!=Empty && (Base<0 || ProfilesById[Base]->ProfileId!=Required))
        return {Fault::Missing,Base,-1};
    for (int I=0; I<Count; ++I)
    {
        if (I==Base) continue;
        const auto& P=*ProfilesById[I];
        if (P.BaseProfileId!=(Base<0?Vanilla:ProfilesById[Base]->ProfileId) ||
            P.BaseRevision!=(Base<0?1:ProfilesById[Base]->ContentRevision)) return {Fault::Base,Base,I};
        if (Base>=0 && !ProfilesById[Base]->AllowedExtensions.Contains(P.ProfileId))
            return {Fault::Permission,Base,I};
    }
    return {Fault::None,Base,-1};
}
}

// Run cl /std:c++20 /Zs Developer\OutpostProviderRules.test.cpp.
// The compiler evaluates the actual shipping resolver, without engine mocks.
#include "../Source/FactoryOutpost/Private/OutpostProfileRules.h"
namespace OutpostSelectionTests
{
using namespace OutpostRules;
constexpr int Native=1;
struct Permission
{
    int Allowed;
    constexpr bool Contains(int Id) const { return Allowed==Id; }
};
struct Request
{
    int ProfileId, BaseProfileId, BaseRevision, ContentRevision;
    Permission AllowedExtensions;
};
constexpr Request Primary{2,0,1,7,{3}}, Add{3,2,7,1,{}}, Other{4,0,1,1,{}};
constexpr Request DefaultAdd{3,1,1,1,{}}, Stale{3,2,6,1,{}}, Denied{4,2,7,1,{}}, WrongBase{3,7,7,1,{}};
constexpr const Request* Pair[]{&Primary,&Add};
constexpr const Request* Standalone[]{&DefaultAdd};
constexpr const Request* Both[]{&Primary,&Other};
constexpr const Request* BadRevision[]{&Primary,&Stale};
constexpr const Request* BadId[]{&Primary,&WrongBase};
constexpr const Request* BadGrant[]{&Primary,&Denied};
constexpr const Request* Duplicate[]{&Primary,&Primary};
constexpr const Request* LaterBase[]{&Add,&Primary};
static_assert(Select(Pair,0,Native,0,0).Reason==Fault::None);
static_assert(Select(Pair,0,Native,2,0).Reason==Fault::Missing);
static_assert(Select(Pair,1,Native,2,0).Base==0);
static_assert(Select(Pair,2,Native,2,0).Reason==Fault::None);
static_assert(Select(LaterBase,2,Native,2,0).Base==1);
static_assert(Select(Standalone,1,Native,0,0).Reason==Fault::None);
static_assert(Select(Standalone,1,Native,0,0).Base==-1);
static_assert(Select(Standalone,1,Native,2,0).Reason==Fault::Missing);
static_assert(Select(Pair,2,Native,4,0).Reason==Fault::Missing);
static_assert(Select(Both,2,Native,0,0).Reason==Fault::Competing);
static_assert(Select(Duplicate,2,Native,0,0).Reason==Fault::Duplicate);
static_assert(Select(BadRevision,2,Native,0,0).Reason==Fault::Base);
static_assert(Select(BadId,2,Native,0,0).Reason==Fault::Base);
static_assert(Select(BadGrant,2,Native,0,0).Reason==Fault::Permission);
}

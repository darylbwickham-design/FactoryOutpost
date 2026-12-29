// Run cl /std:c++20 /Zs Developer\OutpostProviderRules.test.cpp.
// Compile-time checks of the shipping resolver and order helpers.
#include "../Source/FactoryOutpost/Private/OutpostProfileRules.h"
#include "../Source/FactoryOutpost/Private/OutpostOrderRules.h"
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

namespace OutpostOrderTests
{
using namespace OutpostOrders;
constexpr auto NoRift=[](int){return false;};
constexpr auto OneRift=[](int I){return I==2;};
constexpr auto TwoRifts=[](int I){return I>0;};
static_assert(MotionSite(-1,false,true,3,OneRift)==Missing);
static_assert(MotionSite(0,true,true,1,NoRift)==0);   // Combined installation
static_assert(MotionSite(2,false,false,3,TwoRifts)==2); // Direct delivery
static_assert(MotionSite(0,false,true,3,NoRift)==Missing);
static_assert(MotionSite(0,false,true,3,OneRift)==2);
static_assert(MotionSite(0,false,true,3,TwoRifts)==Ambiguous);

struct Cost { int ItemClass, Amount; };
struct Bill
{
    Cost Rows[2]{{1,5},{2,3}};
    constexpr int Num() const { return 2; }
    constexpr Cost operator[](int I) const { return Rows[I]; }
};
struct ItemData
{
    int Kind, State;
    constexpr int GetItemClass() const { return Kind; }
};
struct Stack { ItemData Item; int NumItems; };
struct Journal
{
    Stack Entries[3]{};
    int Size=0;
    constexpr void Add(Stack S){ Entries[Size++]=S; }
    constexpr int Num() const { return Size; }
    constexpr Stack operator[](int I) const { return Entries[I]; }
};
struct Inventory
{
    Stack Slots[3]{{{1,10},2},{{1,20},4},{{2,30},3}};
    bool Locked=false, ShortLast=false, Invalidate=false, Valid=true;
    constexpr bool IsLocked() const { return Locked; }
    constexpr int GetNumItems(int Kind) const
    {
        int N=0;
        for (const auto& S:Slots) if (S.Item.Kind==Kind) N+=S.NumItems;
        return N;
    }
    constexpr int FindFirstIndexWithItemType(int Kind) const
    {
        for (int I=0; I<3; ++I) if (Slots[I].Item.Kind==Kind && Slots[I].NumItems>0) return I;
        return -1;
    }
    constexpr bool GetStackFromIndex(int I,Stack& S) const { S=Slots[I]; return true; }
    constexpr void RemoveFromIndex(int I,int N)
    {
        Slots[I].NumItems-=(I==2 && ShortLast)?1:N;
        if (Invalidate) Valid=false;
    }
};
enum class Scenario { Success, MissingItem, Locked, Duplicate, Short, Interrupted, Overflow };
constexpr bool TestPayment(Scenario Case)
{
    Inventory Bag;
    Journal Removed, Overflow;
    Bill Costs;
    if (Case==Scenario::MissingItem) Costs.Rows[1].Amount=4;
    if (Case==Scenario::Duplicate) Costs.Rows[1].ItemClass=1;
    Bag.Locked=Case==Scenario::Locked;
    Bag.ShortLast=Case==Scenario::Short || Case==Scenario::Overflow;
    Bag.Invalidate=Case==Scenario::Interrupted;
    const bool Paid=Debit<Stack>(Bag,Costs,Removed,[&](){return Bag.Valid;});
    if (Case==Scenario::Success) return Paid && Bag.GetNumItems(1)==1 && Bag.GetNumItems(2)==0 && Removed.Num()==3;
    if (Paid) return false;
    if (Bag.Invalidate) return Removed.Num()==1 && Removed[0].NumItems==2 && Removed[0].Item.State==10;
    if (!Bag.ShortLast) return Removed.Num()==0 && Bag.GetNumItems(1)==6 && Bag.GetNumItems(2)==3;
    if (Removed.Num()!=3 || Removed[2].NumItems!=1) return false;
    Refund(Removed,Overflow,[&](Stack S)
    {
        const int N=Case==Scenario::Overflow && S.Item.State==20?1:S.NumItems;
        Bag.Slots[S.Item.State/10-1].NumItems+=N;
        return N;
    });
    if (Bag.GetNumItems(2)!=3 || Bag.Slots[0].NumItems!=2) return false;
    if (Case==Scenario::Short) return Overflow.Num()==0 && Bag.Slots[1].NumItems==4;
    return Overflow.Num()==1 && Overflow[0].NumItems==2 && Overflow[0].Item.State==20 && Bag.GetNumItems(1)==4;
}
static_assert(TestPayment(Scenario::Success));
static_assert(TestPayment(Scenario::MissingItem));
static_assert(TestPayment(Scenario::Locked));
static_assert(TestPayment(Scenario::Duplicate));
static_assert(TestPayment(Scenario::Short));
static_assert(TestPayment(Scenario::Interrupted));
static_assert(TestPayment(Scenario::Overflow));
}

#pragma once

// Shared with the offline provider tests. A delivery terminal and the hardware
// playing an order's movements need not be the same site.
namespace OutpostOrders
{
constexpr int Missing=-1;
constexpr int Ambiguous=-2;

template<class HasRift>
constexpr int MotionSite(int Terminal,bool Combined,bool AtHub,int Count,HasRift IsRift)
{
    if (Terminal<0 || Terminal>=Count) return Missing;
    if (Combined || !AtHub) return Terminal;
    int Found=Missing;
    for (int I=0; I<Count; ++I)
    {
        if (!IsRift(I)) continue;
        if (Found!=Missing) return Ambiguous;
        Found=I;
    }
    return Found;
}

// Synchronous, authority-only. Keep the actual item state for each removed
// stack. The caller must return the journal on any failed pre-commit check.
template<class Stack,class Inventory,class Costs,class Journal,class Valid>
constexpr bool Debit(Inventory& Bag,const Costs& Bill,Journal& Removed,Valid StillValid)
{
    int Before[64]{};
    if (Bill.Num()>64 || !StillValid() || Bag.IsLocked()) return false;
    for (int I=0; I<Bill.Num(); ++I)
    {
        const auto& Cost=Bill[I];
        if (!Cost.ItemClass || Cost.Amount<=0) return false;
        for (int J=0; J<I; ++J) if (Bill[J].ItemClass==Cost.ItemClass) return false;
        Before[I]=Bag.GetNumItems(Cost.ItemClass);
        if (Before[I]<Cost.Amount) return false;
    }
    for (int I=0; I<Bill.Num(); ++I)
    {
        const auto& Cost=Bill[I];
        int Remaining=Cost.Amount;
        while (Remaining>0)
        {
            if (!StillValid() || Bag.IsLocked()) return false;
            const int Count=Bag.GetNumItems(Cost.ItemClass);
            if (Count!=Before[I]-(Cost.Amount-Remaining)) return false;
            const int Slot=Bag.FindFirstIndexWithItemType(Cost.ItemClass);
            Stack Part{};
            if (Slot<0 || !Bag.GetStackFromIndex(Slot,Part) || Part.NumItems<=0 ||
                Part.Item.GetItemClass()!=Cost.ItemClass) return false;
            const int Take=Part.NumItems<Remaining ? Part.NumItems : Remaining;
            Bag.RemoveFromIndex(Slot,Take);
            const int Delta=Count-Bag.GetNumItems(Cost.ItemClass);
            if (Delta>0)
            {
                Part.NumItems=Delta < Take ? Delta : Take;
                Removed.Add(Part);
            }
            if (Delta!=Take) return false;
            Remaining-=Take;
        }
    }
    if (!StillValid() || Bag.IsLocked()) return false;
    for (int I=0; I<Bill.Num(); ++I)
        if (Bag.GetNumItems(Bill[I].ItemClass)!=Before[I]-Bill[I].Amount) return false;
    return true;
}

// Only stacks which did not fit back into the original inventory go to a crate.
template<class Journal,class Restore>
constexpr void Refund(const Journal& Removed,Journal& Overflow,Restore TryReturn)
{
    for (int I=0; I<Removed.Num(); ++I)
    {
        auto Stack=Removed[I];
        const int Returned=TryReturn(Stack);
        Stack.NumItems-=Returned;
        if (Stack.NumItems>0) Overflow.Add(Stack);
    }
}
}
